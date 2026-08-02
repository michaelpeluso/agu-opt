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
//   - When no low-degree node remains, pick the spill candidate minimizing
//     spill_cost / current_degree (Briggs 1994 §2) and push it optimistically
//     (the actual spill decision is deferred to select).  With unit costs
//     (get_cost omitted) this selects the maximum-degree node, whose removal
//     relieves the most pressure per unit cost.
//
// get_k(node_idx)    → number of available physical registers for that node's
//                      register class (TRI->getRegClass() size in LLVM, or a
//                      fixed k in tests).
// get_cost(node_idx) → estimated cost of spilling that node (loop-depth-
//                      weighted def/use count per Briggs §2; LI.weight() in
//                      the LLVM plugin).  Omit (nullptr) for unit costs.
void simplify_and_push(std::vector<IGNode>             &nodes,
                       std::stack<unsigned>             &stk,
                       const std::function<unsigned(unsigned)> &get_k,
                       const std::function<float(unsigned)>    &get_cost = nullptr);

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

// ── Interference graph construction ──────────────────────────────────────────
//
// Builds an n-node IGNode adjacency structure from a pairwise interference
// test — O(n^2), polynomial, no brute-force enumeration. LLVM-agnostic:
// `interferes(i, j)` is supplied by the caller (e.g. LiveInterval::overlaps
// for the real allocator; a hardcoded table for a unit test such as Briggs
// et al.'s "diamond graph" example). Keeps graph-building out of the LLVM
// plugin entirely — cb_regalloc_plugin.cpp only supplies the predicate.
std::vector<IGNode> build_interference_graph(
    int n, const std::function<bool(int, int)> &interferes);

// ── Color-preference hints from copy affinities ───────────────────────────────
//
// George & Appel (1996) §6 treat copies between a temporary and a machine
// register as coalescing candidates with a precolored node.  Expressed here
// as coloring preferences: each (node, color) pair records "node was copied
// to/from physical register `color`"; the affinity propagates to the node's
// whole coalesce class (class_of = UF find), so any member colored first
// steers the rest.  If the preferred color is free at select time, the copy
// becomes an identity move the rewriter deletes.
//
// Colors are opaque unsigned ids — no LLVM types.  Returns, per node, its
// class's preference list in first-seen order (deduped).
std::vector<std::vector<unsigned>> build_color_hints(
    int n,
    const std::vector<std::pair<unsigned, unsigned>> &affinities,
    const std::function<unsigned(unsigned)>          &class_of);

} // namespace cb
