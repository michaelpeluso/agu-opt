#pragma once
// opt/algorithms/cb_coloring.h — Chaitin-Briggs (1994) optimistic-coloring
// simplify-and-push and select phases.
//
// This file provides the architecture-independent parts of the allocator:
//   IGNode              — interference-graph node (adjacency, degree, state)
//   simplify_and_push   — push low-degree nodes; optimistically push spill
//                         candidates (Briggs 1994)
//   select_and_assign   — pop, invoke try_color callback; spill if it fails
//
// Physical-register assignment (tryColor) is a callback supplied by the LLVM
// plugin because it must consult LiveRegMatrix / VirtRegMap.  The plugin is
// therefore a thin adapter; all coloring control flow lives here.

#include <climits>
#include <functional>
#include <stack>
#include <unordered_set>
#include <vector>

namespace cb {

// ── Interference graph node ───────────────────────────────────────────────────

struct IGNode {
    unsigned id          = 0;
    std::unordered_set<unsigned> adj; // indices of interfering nodes
    int      degree      = 0;        // live degree (decremented during simplify)
    bool     removed     = false;    // pushed onto select stack
    bool     colored     = false;    // assigned a physical register
    bool     spill_cand  = false;    // pushed optimistically (Briggs)
};

// ── Simplify-and-push ─────────────────────────────────────────────────────────
//
// Phase 1 of Chaitin-Briggs optimistic coloring:
//   - Repeatedly remove low-degree (< k) nodes from the graph, pushing them
//     onto `stk` for later coloring.
//   - When no low-degree node remains, pick the minimum-degree spill candidate
//     and push it optimistically (Briggs: it may still be colorable later).
//
// get_k(node_idx) → number of available physical registers for that node's
// register class (TRI->getRegClass() size in LLVM, or a fixed k in tests).
void simplify_and_push(std::vector<IGNode>             &nodes,
                       std::stack<unsigned>             &stk,
                       const std::function<unsigned(unsigned)> &get_k);

// ── Select-and-assign ─────────────────────────────────────────────────────────
//
// Phase 2 of Chaitin-Briggs optimistic coloring:
//   - Pop each node from `stk` and call try_color(idx).
//   - If try_color returns false the node cannot be colored; on_spill(idx) is
//     called so the caller can record a stack-slot assignment.
//
// try_color(idx) → bool   : attempt to assign a physical register; return true
//                           on success.  The callback owns the assignment record
//                           (e.g. VRM->assignVirt2Phys in the LLVM plugin).
// on_spill(idx)            : called for each uncolorable node so the caller can
//                           assign a stack slot (VRM->assignVirt2StackSlot).
//
// Returns the number of spilled (uncolored) nodes.
int select_and_assign(std::vector<IGNode>                  &nodes,
                      std::stack<unsigned>                  &stk,
                      const std::function<bool(unsigned)>   &try_color,
                      const std::function<void(unsigned)>   &on_spill);

} // namespace cb
