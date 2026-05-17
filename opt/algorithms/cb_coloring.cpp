// opt/algorithms/cb_coloring.cpp — Chaitin-Briggs simplify-and-push and
// select-and-assign phases.

#include "opt/algorithms/cb_coloring.h"

namespace cb {

void simplify_and_push(std::vector<IGNode>              &nodes,
                       std::stack<unsigned>              &stk,
                       const std::function<unsigned(unsigned)> &get_k) {
    for (auto &nd : nodes) nd.removed = false;
    unsigned remaining = (unsigned)nodes.size();

    while (remaining > 0) {
        // Pass 1: push every node whose live degree < k.
        bool any = false;
        for (unsigned i = 0; i < nodes.size(); ++i) {
            if (nodes[i].removed) continue;
            unsigned k = get_k(i);
            if (nodes[i].degree < (int)k) {
                stk.push(i);
                nodes[i].removed = true;
                for (unsigned adj : nodes[i].adj)
                    if (!nodes[adj].removed) --nodes[adj].degree;
                --remaining;
                any = true;
            }
        }

        // Pass 2 (Briggs optimistic): no low-degree node; push spill candidate.
        if (!any && remaining > 0) {
            unsigned best = UINT_MAX; int best_deg = INT_MAX;
            for (unsigned i = 0; i < nodes.size(); ++i)
                if (!nodes[i].removed && nodes[i].degree < best_deg)
                    { best = i; best_deg = nodes[i].degree; }
            if (best == UINT_MAX) break;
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
                      const std::function<void(unsigned)>   &on_spill) {
    int spilled = 0;
    while (!stk.empty()) {
        unsigned idx = stk.top(); stk.pop();
        if (try_color(idx)) {
            nodes[idx].colored = true;
        } else {
            on_spill(idx);
            ++spilled;
        }
    }
    return spilled;
}

} // namespace cb
