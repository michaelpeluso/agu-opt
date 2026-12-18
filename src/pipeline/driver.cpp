// src/pipeline/driver.cpp
// Stage glue for driver.h. Every algorithm called here lives in src/ir,
// src/algorithms or src/model; this file only converts between them.

#include "pipeline/driver.h"

#include "ir/blocks.h"
#include "algorithms/cb_coloring.h"
#include "model/agu_cost.h"

#include <algorithm>
#include <map>
#include <set>
#include <stack>
#include <tuple>

using std::vector;

namespace pipeline {

namespace {

// Briggs optimistic coloring over the webs with k = G; color -1 means spilled.
vector<int> allocate(const Report &r, int G)
{
    const int n = (int)r.webs.size();
    std::map<string, int> index;
    for (int i = 0; i < n; ++i) index[r.webs[i].name] = i;

    std::set<std::pair<int, int>> edge;
    for (const auto &[a, b] : r.interference)
    {
        edge.insert({index[a], index[b]});
        edge.insert({index[b], index[a]});
    }

    vector<cb::IGNode> nodes = cb::build_interference_graph(n, [&](int i, int j) { return edge.count({i, j}) > 0; });

    std::stack<unsigned> stk;
    cb::simplify_and_push(nodes, stk, [G](unsigned) { return (unsigned)G; });

    vector<int> color(n, -1);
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

    return color;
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

    // Which variables stay in memory after register allocation.
    std::set<string> in_memory;
    if (opt.G > 0)
    {
        r.color = allocate(r, opt.G);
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
