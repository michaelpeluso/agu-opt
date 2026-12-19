// src/pipeline/driver.cpp
// Stage glue for driver.h. Every algorithm called here lives in src/ir,
// src/algorithms or src/model; this file only converts between them.

#include "pipeline/driver.h"

#include "ir/blocks.h"
#include "algorithms/cb_coloring.h"
#include "algorithms/irc_coalesce.h"
#include "model/agu_cost.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <stack>
#include <tuple>
#include <unordered_set>

using std::vector;

namespace pipeline {

namespace {

// Copies as (dst, src) web pairs. A copy whose destination is dead or whose
// source was never defined starts no web, so there is nothing to merge.
vector<std::pair<int, int>> copy_webs(const ir::Function &f, const vector<ir::Web> &webs)
{
    std::map<std::pair<int, string>, int> web_at;  // (line, variable) -> web live there
    for (int i = 0; i < (int)webs.size(); ++i)
    {
        for (int line : webs[i].lines) web_at[{line, webs[i].var}] = i;
    }

    vector<std::pair<int, int>> out;
    for (int line = 0; line < (int)f.code.size(); ++line)
    {
        const ir::Instr &ins = f.code[line];
        if (ins.copy_src < 0) continue;

        const auto dst = web_at.find({line, ins.defs[0]});
        const auto src = web_at.find({ins.copy_src, f.code[ins.copy_src].uses[0]});
        if (dst == web_at.end() || src == web_at.end()) continue;
        if (dst->second == src->second) continue;  // both ends already one web

        out.emplace_back(dst->second, src->second);
    }

    return out;
}

// Briggs optimistic coloring over the webs with k = G; color -1 means spilled.
// Coalescing first merges copy-related webs that pass the conservative tests,
// and each merged class is then colored as one node.
void allocate(Report &r, int G, bool coalesce)
{
    const int n = (int)r.webs.size();
    std::map<string, int> index;
    for (int i = 0; i < n; ++i) index[r.webs[i].name] = i;

    vector<std::unordered_set<unsigned>> adj(n);
    for (const auto &[a, b] : r.interference)
    {
        adj[index[a]].insert(index[b]);
        adj[index[b]].insert(index[a]);
    }

    irc::UF uf(n);
    if (coalesce && n <= UINT16_MAX)  // irc numbers nodes with 16 bits
    {
        irc::InterferenceGraph g = irc::from_adjacency(n, [&](int i) { return adj[i]; });
        vector<std::pair<uint16_t, uint16_t>> pairs;
        for (const auto &[d, s] : r.copies) pairs.emplace_back((uint16_t)d, (uint16_t)s);
        irc::coalesce_pairs(g, uf, pairs, G);
    }

    // A copy is gone once both ends share a class, even when a later merge joined them.
    r.coalesced.clear();
    for (const auto &[d, s] : r.copies) r.coalesced.push_back(uf.find((uint16_t)d) == uf.find((uint16_t)s));
    r.merged = (int)std::count(r.coalesced.begin(), r.coalesced.end(), true);

    vector<int> class_of(n, -1);
    int classes = 0;
    for (int i = 0; i < n; ++i)
    {
        const int root = uf.find((uint16_t)i);
        if (class_of[root] < 0) class_of[root] = classes++;
        class_of[i] = class_of[root];
    }

    // A class interferes with every class any of its webs interferes with.
    std::set<std::pair<int, int>> edge;
    for (int i = 0; i < n; ++i)
    {
        for (unsigned j : adj[i]) edge.insert({class_of[i], class_of[j]});
    }

    vector<cb::IGNode> nodes = cb::build_interference_graph(classes, [&](int i, int j) { return edge.count({i, j}) > 0; });

    std::stack<unsigned> stk;
    cb::simplify_and_push(nodes, stk, [G](unsigned) { return (unsigned)G; });

    vector<int> color(classes, -1);
    const auto try_color = [&](unsigned i)
    {
        vector<bool> taken(G, false);
        for (unsigned nb : nodes[i].adj)
        {
            if (color[nb] >= 0) taken[color[nb]] = true;
        }
        for (int c = 0; c < G; ++c)
        {
            if (!taken[c]) { color[i] = c; return true; }
        }
        return false;
    };
    cb::select_and_assign(nodes, stk, try_color, [](unsigned) {});

    r.color.assign(n, -1);
    for (int i = 0; i < n; ++i) r.color[i] = color[class_of[i]];
}

string join(const vector<int> &ids, const vector<string> &names)
{
    string s;
    for (int v : ids) s += (s.empty() ? "" : " ") + names[v];
    return s;
}

} // namespace

Report run(const ir::Function &f, const Options &opt)
{
    Report r;
    r.function = f.name;

    r.block_of = ir::basic_blocks(f);
    r.cfg = ir::control_flow_graph(f, r.block_of);
    r.live = ir::liveness(f);
    r.webs = ir::webs(f, r.live);
    r.interference = ir::interference_graph(f, r.live, r.webs);
    r.copies = copy_webs(f, r.webs);

    // Which variables stay in memory after register allocation.
    std::set<string> in_memory;
    if (opt.G > 0)
    {
        allocate(r, opt.G, opt.coalesce);
        for (size_t i = 0; i < r.webs.size(); ++i)
        {
            if (r.color[i] < 0) in_memory.insert(r.webs[i].var);
        }
    }
    else
    {
        r.color.assign(r.webs.size(), -1);
        for (const ir::Instr &ins : f.code)
        {
            in_memory.insert(ins.uses.begin(), ins.uses.end());
            in_memory.insert(ins.defs.begin(), ins.defs.end());
        }
    }

    // Access sequence per block: sources, then destination (hw4 order).
    std::map<string, int> id;
    int blocks = 0;
    for (int b : r.block_of) blocks = std::max(blocks, b);
    r.sequences.assign(blocks, {});

    for (size_t i = 0; i < f.code.size(); ++i)
    {
        const ir::Instr &ins = f.code[i];
        if (ins.is_label) continue;

        vector<string> touched = ins.uses;
        touched.insert(touched.end(), ins.defs.begin(), ins.defs.end());
        for (const string &v : touched)
        {
            if (!in_memory.count(v)) continue;
            if (!id.count(v)) { id[v] = (int)r.memory_vars.size(); r.memory_vars.push_back(v); }
            r.sequences[r.block_of[i] - 1].push_back(id[v]);
        }
    }

    // Sum the per-block access graphs.
    const int n = (int)r.memory_vars.size();
    std::map<std::pair<int, int>, int> weight;
    for (const vector<int> &seq : r.sequences)
    {
        for (const auto &[u, v, w] : mwpc::build_access_graph(n, seq)) weight[{u, v}] += w;
    }
    for (const auto &[uv, w] : weight) r.access_graph.emplace_back(uv.first, uv.second, w);

    // Ids follow first access, so the identity is the order-of-first-use layout.
    for (int v = 0; v < n; ++v) r.first_use.push_back(v);
    r.greedy = mwpc::solve(n, r.access_graph);

    r.first_use_cost = agu::soa_cost(n, r.first_use, r.access_graph, opt.R);
    r.greedy_cost = agu::soa_cost(n, r.greedy, r.access_graph, opt.R);

    if (n <= opt.max_brute)
    {
        const agu::BruteForceResult best = agu::brute_force_optimal_soa(n, r.access_graph, opt.R, opt.max_brute);
        r.optimal = best.layout;
        r.optimal_cost = best.cost;
    }

    return r;
}

void print(const ir::Function &f, const Report &r, const Options &opt, std::ostream &out)
{
    out << "function " << r.function << "\n";

    int blocks = 0;
    for (int b : r.block_of) blocks = std::max(blocks, b);
    out << "\n1. basic blocks: " << blocks << "\n";
    for (size_t i = 0; i < f.code.size(); ++i)
    {
        const string tag = r.block_of[i] ? "B" + std::to_string(r.block_of[i]) : "  ";
        out << "   " << tag << (r.block_of[i] >= 10 ? " " : "  ") << f.code[i].text << "\n";
    }

    out << "\n2. control-flow graph:";
    for (const auto &[a, b] : r.cfg) out << "  B" << a << "->B" << b;
    out << "\n";

    size_t widest = 0;
    int widest_line = 0;
    for (size_t i = 0; i < r.live.live_in.size(); ++i)
    {
        if (r.live.live_in[i].size() > widest) { widest = r.live.live_in[i].size(); widest_line = (int)i; }
    }
    out << "\n3. liveness: at most " << widest << " variables live at once (line " << widest_line << ")\n";

    out << "\n4. webs:";
    for (const ir::Web &w : r.webs) out << " " << w.name;
    out << "\n   interference:";
    for (const auto &[a, b] : r.interference) out << "  " << a << "-" << b;
    out << "\n";

    if (opt.G > 0)
    {
        out << "\n5. register allocation, G = " << opt.G << ":";
        for (size_t i = 0; i < r.webs.size(); ++i)
            out << "  " << r.webs[i].name << "=" << (r.color[i] < 0 ? string("spill") : "r" + std::to_string(r.color[i]));
        out << "\n";

        if (!r.copies.empty())
        {
            out << "   copies, " << r.merged << " of " << r.copies.size() << " coalesced:";
            for (size_t k = 0; k < r.copies.size(); ++k)
            {
                const auto &[d, s] = r.copies[k];
                out << "  " << r.webs[d].name << "<-" << r.webs[s].name << (r.coalesced[k] ? " merged" : " kept");
            }
            out << "\n";
        }
    }
    else
    {
        out << "\n5. register allocation: skipped (G = 0), every variable stays in memory\n";
    }

    out << "\n6. access sequence per block, variables in memory:\n";
    for (size_t b = 0; b < r.sequences.size(); ++b)
    {
        if (!r.sequences[b].empty()) out << "   B" << b + 1 << ": " << join(r.sequences[b], r.memory_vars) << "\n";
    }

    out << "\n7. access graph:";
    vector<std::tuple<int, int, int>> sorted = r.access_graph;
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto &x, const auto &y) { return std::get<2>(x) > std::get<2>(y); });
    for (const auto &[u, v, w] : sorted) out << "  " << r.memory_vars[u] << "-" << r.memory_vars[v] << " " << w;
    out << "\n";

    out << "\n8. layout and cost, one address register, R = " << opt.R << ":\n";
    out << "   first use   " << join(r.first_use, r.memory_vars) << "   cost " << r.first_use_cost << "\n";
    out << "   greedy      " << join(r.greedy, r.memory_vars) << "   cost " << r.greedy_cost << "\n";
    if (r.optimal_cost >= 0)
        out << "   optimal     " << join(r.optimal, r.memory_vars) << "   cost " << r.optimal_cost << "\n";
    else
        out << "   optimal     not computed: " << r.memory_vars.size() << " variables > " << opt.max_brute << "\n";
}

} // namespace pipeline
