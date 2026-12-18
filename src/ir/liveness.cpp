// src/ir/liveness.cpp
// Liveness, webs and interference declared in liveness.h, ported from the
// author's hw3 Python. Same traversal orders, so web numbering matches it.

#include "ir/liveness.h"

#include <algorithm>
#include <deque>
#include <map>

using std::vector;

namespace ir {

namespace {

bool contains(const vector<string> &v, const string &s)
{
    return std::find(v.begin(), v.end(), s) != v.end();
}

int find_root(std::map<int, int> &parent, int x)
{
    while (parent[x] != x)
    {
        parent[x] = parent[parent[x]];  // path halving
        x = parent[x];
    }
    return x;
}

} // namespace

Liveness liveness(const Function &f)
{
    const int n = (int)f.code.size();
    Liveness lv;
    lv.succ.assign(n, {});
    lv.live_in.assign(n, {});
    lv.live_out.assign(n, {});

    // next non-label line after i, or -1
    const auto next_instr = [&](int i)
    {
        for (int j = i + 1; j < n; ++j)
        {
            if (!f.code[j].is_label) return j;
        }
        return -1;
    };

    std::map<string, int> label_to_instr;
    for (int i = 0; i < n; ++i)
    {
        if (f.code[i].is_label) label_to_instr[f.code[i].label] = next_instr(i);
    }

    for (int i = 0; i < n; ++i)
    {
        const Instr &ins = f.code[i];
        if (ins.is_label) continue;

        if (ins.ends_block)
        {
            for (const string &t : ins.targets)
            {
                const auto it = label_to_instr.find(t);
                if (it != label_to_instr.end() && it->second >= 0) lv.succ[i].push_back(it->second);
            }
        }
        if (!ins.ends_block || ins.falls_through)
        {
            const int nx = next_instr(i);
            if (nx >= 0) lv.succ[i].push_back(nx);
        }
    }

    bool changed = true;
    while (changed)
    {
        changed = false;
        for (int i = n - 1; i >= 0; --i)  // backward problem: bottom to top converges fastest
        {
            const Instr &ins = f.code[i];
            if (ins.is_label) continue;

            std::set<string> out;
            for (int s : lv.succ[i]) out.insert(lv.live_in[s].begin(), lv.live_in[s].end());

            std::set<string> in(ins.uses.begin(), ins.uses.end());
            for (const string &v : out)
            {
                if (!contains(ins.defs, v)) in.insert(v);  // OUT - DEF
            }

            if (in != lv.live_in[i] || out != lv.live_out[i])
            {
                lv.live_in[i] = in;
                lv.live_out[i] = out;
                changed = true;
            }
        }
    }

    return lv;
}

vector<Web> webs(const Function &f, const Liveness &lv)
{
    const int n = (int)f.code.size();

    struct Chain {
        int def_line;
        std::set<int> uses;       // lines that read the definition
        std::set<int> reachable;  // lines the definition reaches
    };

    vector<string> var_order;  // variables by first definition, like the Python dict
    std::map<string, vector<Chain>> chains;

    for (int line = 0; line < n; ++line)
    {
        const Instr &ins = f.code[line];
        if (ins.is_label) continue;

        for (const string &d : ins.defs)
        {
            if (!lv.live_out[line].count(d)) continue;  // dead definition, no web

            Chain c;
            c.def_line = line;
            std::set<int> visited;
            std::deque<int> queue(lv.succ[line].begin(), lv.succ[line].end());

            // Forward search to every use this definition reaches.
            while (!queue.empty())
            {
                const int nx = queue.front();
                queue.pop_front();
                if (!visited.insert(nx).second) continue;

                const Instr &next = f.code[nx];
                const bool used = contains(next.uses, d);
                if (used) c.uses.insert(nx);

                if (contains(next.defs, d))  // redefined: the search stops here
                {
                    if (used) c.reachable.insert(nx);
                    continue;
                }

                c.reachable.insert(nx);
                for (int s : lv.succ[nx])
                {
                    if (!visited.count(s)) queue.push_back(s);
                }
            }
            c.reachable.insert(line);

            if (c.uses.empty()) continue;
            if (!chains.count(d)) var_order.push_back(d);
            chains[d].push_back(c);
        }
    }

    vector<Web> result;
    for (const string &var : var_order)
    {
        const vector<Chain> &cs = chains[var];

        // Chains sharing a use belong to one web.
        std::map<int, int> parent;
        for (int i = 0; i < (int)cs.size(); ++i) parent[i] = i;

        std::map<int, int> use_to_chain;  // use line -> first chain reading it
        for (int i = 0; i < (int)cs.size(); ++i)
        {
            for (int u : cs[i].uses)
            {
                const auto it = use_to_chain.find(u);
                if (it == use_to_chain.end()) { use_to_chain[u] = i; continue; }

                const int ra = find_root(parent, it->second), rb = find_root(parent, i);
                if (ra != rb) parent[ra] = rb;
            }
        }

        std::map<int, vector<int>> groups;
        for (int i = 0; i < (int)cs.size(); ++i) groups[find_root(parent, i)].push_back(i);

        vector<vector<int>> ordered;
        for (auto &[root, g] : groups) ordered.push_back(g);
        std::sort(ordered.begin(), ordered.end(), [&](const vector<int> &x, const vector<int> &y)
        {
            return cs[x[0]].def_line < cs[y[0]].def_line;
        });

        int count = 0;
        for (const vector<int> &g : ordered)
        {
            std::set<int> live_range;
            for (int i : g)
            {
                for (int line : cs[i].reachable)
                {
                    if (f.code[line].is_label) continue;
                    if (lv.live_in[line].count(var) || lv.live_out[line].count(var)) live_range.insert(line);
                }
            }

            Web w;
            w.var = var;
            w.name = var + std::to_string(++count);
            w.lines.assign(live_range.begin(), live_range.end());
            result.push_back(w);
        }
    }

    return result;
}

vector<std::pair<string, string>> interference_graph(
    const Function &f,
    const Liveness &lv,
    const vector<Web> &ws
) {
    std::map<std::pair<int, string>, string> web_at;  // (line, variable) -> web live there
    for (const Web &w : ws)
    {
        for (int line : w.lines) web_at[{line, w.var}] = w.name;
    }

    std::set<std::pair<string, string>> edges;
    const auto add_clique = [&](int line, const std::set<string> &live)
    {
        vector<string> names;
        for (const string &v : live)
        {
            const auto it = web_at.find({line, v});
            if (it != web_at.end()) names.push_back(it->second);
        }
        std::sort(names.begin(), names.end());
        names.erase(std::unique(names.begin(), names.end()), names.end());

        for (size_t a = 0; a < names.size(); ++a)
        {
            for (size_t b = a + 1; b < names.size(); ++b) edges.insert({names[a], names[b]});
        }
    };

    for (int i = 0; i < (int)f.code.size(); ++i)
    {
        if (f.code[i].is_label) continue;
        add_clique(i, lv.live_in[i]);
        add_clique(i, lv.live_out[i]);
    }

    return vector<std::pair<string, string>>(edges.begin(), edges.end());
}

} // namespace ir
