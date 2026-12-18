// src/algorithms/cb_coloring.cpp
// Implements the simplify-and-push and select-and-assign phases, plus the
// supporting graph builders.

#include "algorithms/cb_coloring.h"

namespace cb {

void simplify_and_push(std::vector<IGNode> &nodes,
                       std::stack<unsigned> &stk,
                       const std::function<unsigned(unsigned)> &get_k,
                       const std::function<float(unsigned)> &get_cost)
{
    for (auto &nd : nodes) nd.removed = false;
    unsigned remaining = (unsigned)nodes.size();

    while (remaining > 0)
    {
        // Pass 1: push every node whose live degree is already below k.
        bool any = false;
        for (unsigned i = 0; i < nodes.size(); ++i)
        {
            if (nodes[i].removed) continue;

            unsigned k = get_k(i);
            if (nodes[i].degree < (int)k)
            {
                stk.push(i);
                nodes[i].removed = true;
                for (unsigned adj : nodes[i].adj)
                    if (!nodes[adj].removed) --nodes[adj].degree;
                --remaining;
                any = true;
            }
        }

        // Pass 2 (Briggs optimistic): no low-degree node remains, so push the
        // candidate minimizing spill_cost / degree instead of giving up.
        // Removing it relieves the most neighbor pressure per unit cost, and
        // it may still find a color at select time.
        if (!any && remaining > 0)
        {
            unsigned best = UINT_MAX;
            float    best_score = 0.0f;
            for (unsigned i = 0; i < nodes.size(); ++i)
            {
                if (nodes[i].removed) continue;

                float cost  = get_cost ? get_cost(i) : 1.0f;
                int   deg   = nodes[i].degree > 0 ? nodes[i].degree : 1;
                float score = cost / (float)deg;
                if (best == UINT_MAX || score < best_score)
                {
                    best = i;
                    best_score = score;
                }
            }
            if (best == UINT_MAX) break;  // every remaining node has degree 0; nothing left to push

            nodes[best].spill_cand = true;
            stk.push(best);
            nodes[best].removed = true;
            for (unsigned adj : nodes[best].adj)
                if (!nodes[adj].removed) --nodes[adj].degree;
            --remaining;
        }
    }
}

int select_and_assign(std::vector<IGNode>                  &nodes,
                      std::stack<unsigned>                  &stk,
                      const std::function<bool(unsigned)>   &try_color,
                      const std::function<void(unsigned)>   &on_spill)
{
    int spilled = 0;
    while (!stk.empty())
    {
        unsigned idx = stk.top(); stk.pop();
        if (try_color(idx))
        {
            nodes[idx].colored = true;
        }
        else
        {
            on_spill(idx);
            ++spilled;
        }
    }
    return spilled;
}

std::vector<std::vector<unsigned>> build_color_hints(
        int n,
        const std::vector<std::pair<unsigned, unsigned>> &affinities,
        const std::function<unsigned(unsigned)>          &class_of)
{
    // Collect each coalesce class's preferred colors in first-seen order.
    std::vector<std::vector<unsigned>> class_prefs(n);
    for (auto &[node, color] : affinities)
    {
        auto &prefs = class_prefs[class_of(node)];
        bool dup = false;
        for (unsigned c : prefs)
        {
            if (c == color) { dup = true; break; }
        }
        if (!dup) prefs.push_back(color);
    }

    // Every node inherits its class's full preference list.
    std::vector<std::vector<unsigned>> hints(n);
    for (int i = 0; i < n; ++i)
        hints[i] = class_prefs[class_of((unsigned)i)];

    return hints;
}

std::vector<IGNode> build_interference_graph(
    int n,
    const std::function<bool(int, int)> &interferes
) {
    std::vector<IGNode> nodes(n);
    for (int i = 0; i < n; ++i) nodes[i].id = (unsigned)i;

    for (int i = 0; i < n; ++i)
    {
        for (int j = i + 1; j < n; ++j)
        {
            if (interferes(i, j))
            {
                nodes[i].adj.insert((unsigned)j);
                nodes[j].adj.insert((unsigned)i);
                ++nodes[i].degree;
                ++nodes[j].degree;
            }
        }
    }
    return nodes;
}

} // namespace cb
