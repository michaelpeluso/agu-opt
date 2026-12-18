// src/algorithms/cb_coloring.h
//
// ABSTRACT
//   Optimistic graph-coloring register allocation: simplifies an interference
//   graph by repeatedly removing low-degree nodes, and when none remain,
//   pushes a spill candidate anyway rather than committing to a spill --
//   optimism that Chaitin's original algorithm lacked. A node pushed
//   optimistically may still find a free color at select time. IGNode is the
//   interference-graph node type; simplify_and_push and select_and_assign are
//   the two coloring phases; build_interference_graph and build_color_hints
//   are the supporting graph-construction utilities.
//
//   Algorithm:
//   simplify:  While some node has degree < k, remove it and push it
//              When all remaining nodes have degree > k. Choose a spill
//              candidate node that minimizes spill_cost / degree and pushes 
//              it optimistically onto the color stack. The actual spill 
//              decision is deferred to select.
//   select:    Pop nodes in LIFO order (reverse of the push order). Assign
//              each the first color not already used by an already-colored
//              neighbor. A node with no color left is spilled here.
//
//   Physical-register assignment (try_color) is a callback supplied by the
//   caller, and ignored by this file.
//
//   References:
//   Briggs, Cooper & Torczon, "Improvements to Graph Coloring Register Allocation"
//   George & Appel, "Iterated Register Coalescing"

#pragma once

#include <climits>
#include <functional>
#include <stack>
#include <unordered_set>
#include <vector>

namespace cb {

struct IGNode {
    unsigned id         = 0;
    std::unordered_set<unsigned> adj;  // indices of interfering nodes
    int      degree     = 0;           // live degree, decremented as neighbors simplify away
    bool     removed    = false;       // pushed onto the select stack
    bool     colored    = false;       // assigned a physical register
    bool     spill_cand = false;       // pushed optimistically (Briggs), not by plain simplify
};

// Phase 1 of Chaitin-Briggs optimistic coloring:
//   - Repeatedly remove low-degree (< k) nodes from the graph, pushing them
//     onto `stk` for later coloring.
//   - When no low-degree node remains, pick the spill candidate minimizing
//     spill_cost / current_degree (Briggs, Sec. 2) and push it optimistically
//     -- the actual spill decision is deferred to select. With unit costs
//     (get_cost omitted) this selects the maximum-degree node, whose removal
//     relieves the most pressure per unit cost.
//
// nodes    : interference graph, mutated in place (degree, removed, spill_cand)
// stk      : output -- nodes in the order they should be popped and colored
// get_k(node_idx)    : number of available colors for that node's register
//                      class (a fixed k in tests; TRI->getRegClass() size in
//                      an LLVM-hosted caller)
// get_cost(node_idx) : estimated cost of spilling that node (omit / nullptr
//                      for unit costs, which reduces the choice to max-degree)
void simplify_and_push(std::vector<IGNode>             &nodes,
                       std::stack<unsigned>             &stk,
                       const std::function<unsigned(unsigned)> &get_k,
                       const std::function<float(unsigned)>    &get_cost = nullptr);

// ── Select-and-assign ─────────────────────────────────────────────────────────
//
// Phase 2 of Chaitin-Briggs optimistic coloring:
//   - Pop each node from `stk` and call try_color(idx).
//   - If try_color returns false the node cannot be colored; on_spill(idx)
//     is called so the caller can record a stack-slot assignment.
//
// nodes     : interference graph; `colored` is set for each success
// stk       : consumed -- popped in LIFO order (reverse of the push order)
// try_color(idx) : attempt to assign a physical register; return true on
//                  success. Owns the assignment record (e.g. VRM->
//                  assignVirt2Phys in an LLVM-hosted caller).
// on_spill(idx)  : called for each uncolorable node so the caller can assign
//                  a stack slot (e.g. VRM->assignVirt2StackSlot).
// returns   : the number of spilled (uncolored) nodes
//
// in  : the Briggs "diamond" -- a 4-cycle 0-1, 1-3, 3-2, 2-0, k=2. Every
//      degree is 2, so simplify_and_push finds nothing to simplify and
//      pushes one node optimistically.
// out : 0 spills, colors=[0, 1, 1, 0]
//      the graph is bipartite (2-colorable) and optimism recovers that,
//      where Chaitin's original algorithm would have spilled unconditionally
int select_and_assign(std::vector<IGNode>                  &nodes,
                      std::stack<unsigned>                  &stk,
                      const std::function<bool(unsigned)>   &try_color,
                      const std::function<void(unsigned)>   &on_spill);

// ── Interference graph construction ──────────────────────────────────────────

// Builds an n-node IGNode adjacency structure from a pairwise interference
// test -- O(n^2), polynomial, no brute-force enumeration. `interferes(i, j)`
// is supplied by the caller (e.g. LiveInterval::overlaps for a real
// allocator; a hardcoded table for a unit test such as Briggs' diamond).
//
// n : number of nodes
// interferes : symmetric predicate on node index pairs
// returns : n IGNodes with adjacency and degree filled in
//
// in  : n=4, interferes(i,j) = true iff i<3 and j<3 (a triangle over
//      {0,1,2}; node 3 isolated)
// out : nodes[0].degree = 2, nodes[1].degree = 2, nodes[2].degree = 2,
//      nodes[3].degree = 0
std::vector<IGNode> build_interference_graph(int n, const std::function<bool(int, int)> &interferes);

// ── Color-preference hints from copy affinities ───────────────────────────────
//
// George & Appel, Sec. 6, treat copies between a temporary and a machine
// register as coalescing candidates with a precolored node. Expressed here
// as coloring preferences: each (node, color) pair records "node was copied
// to/from physical register `color`"; the affinity propagates to the node's
// whole coalesce class (class_of = a union-find find, e.g. irc::UF::find),
// so any member colored first steers the rest. If the preferred color is
// still free at select time, the copy becomes an identity move the caller
// can delete.
//
// n : number of nodes
// affinities : (node, color) pairs recording an observed copy
// class_of : maps a node to its coalesce-class representative
// returns : per node, its class's preference list in first-seen order, deduped
std::vector<std::vector<unsigned>> build_color_hints(
    int n,
    const std::vector<std::pair<unsigned, unsigned>> &affinities,
    const std::function<unsigned(unsigned)>          &class_of);

} // namespace cb
