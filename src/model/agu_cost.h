// src/model/agu_cost.h
//
// ABSTRACT
//   Scores a memory layout against a DSP's address generation unit: given a
//   weighted access graph and how far the AGU auto-modifies for free (R), how
//   many explicit address-arithmetic instructions does that layout cost? Also
//   covers multiple address registers (GOA) and a brute-force exact oracle
//   used to validate the heuristic solvers.
//
//   Cost Model:
//   An address register (AR) walks a linear memory layout of variables. Every
//   load/store bundles ONE FREE address-register modification of magnitude <= R.
//   Any larger movement costs exactly one explicit address-arithmetic
//   instruction regardless of distance. Because AGUs generate stack pointer
//   modify instructions, so a jump of any size is one instruction.
//
//   SOA_cost(layout) = sum of w(u,v) over access-graph edges (u,v)
//                      whose endpoints sit further than R apart in the layout
//
//   GOA_cost         = sum of SOA_cost over each AR's own subsequence
//                      + A            (one unavoidable initial load per AR)
//
//   References:
//   Liao et al., "Storage Assignment to Decrease Code Size"
//   Junger & Mallach, "Solving the Simple Offset Assignment Problem as a Traveling Salesman"

#pragma once

#include "algorithms/mwpc.h"

#include <vector>

using std::vector;

namespace agu {

// Parameterized abstract DSP. Decides which variables spill to memory during register allocation.
struct Machine {
    int G = 8;  // general-purpose data registers
    int A = 1;  // address registers driving the AGU  (A == 1 is SOA)
    int R = 1;  // bundled auto-modify range: addr regs update by [-R, +R] (AGU's "free" distance)
};

// Invert a layout permutation into a position lookup.
//
// n_vars   : number of vertices in the access graph (<= layout.size())
// layout   : an order permutation of the variables (order in memory)
// returns  : a vector of memory slots, indexed by variable id, giving the slot holding that variable
//
// layout[i] = variable stored at memory slot i
// result[v] = memory slot holding variable v
//
// in  : n_vars = 4, layout = [2, 0, 3, 1]
// out : [1, 3, 0, 2]
//      var 0 sits in slot 1, var 1 in slot 3, var 2 in slot 0, var 3 in slot 2
vector<int> positions_of(int n_vars, const vector<int> &layout);

// Cost of one layout under a single address register.
//
// n_vars   : number of vertices in the access graph (<= layout.size())
// layout   : a permutation of the variables (memory order)
// edges    : weighted access graph, (u, v, weight)
// R        : bundled auto-modify range (AGU's "free" distance)
// returns  : sum of weights of edges whose endpoints sit further than R apart 
//          in the layout
//
// Edges touching variables absent from `layout` are skipped. AR only 
// calculates the access path for its share of variables under GOA.
//
// in  : n_vars = 4, layout = [0, 1, 2, 3], edges = {(0,1,5), (0,3,2)}, R = 1
// out : 2
//      edge (0,1): slots 0 and 1 are 1 apart, within R -> free
//      edge (0,3): slots 0 and 3 are 3 apart, beyond R -> pay its weight, 2
int soa_cost(int n_vars, const vector<int> &layout, const EdgeList &edges, int R);

// Extract the subsequence of accesses belonging to one address register.
//
// seq          : the full access sequence (variable ids in program order)
// ar_of_var    : vector of which AR owns each variable, in [0, m.A)
// ar           : which AR's subsequence to extract
// returns      : a vector of variable ids in program order, containing only those
//              variables assigned to the given AR
//
// ar_of_var[v] = which AR owns variable v, in [0, m.A)
//
// Each AR sees only the accesses to its own variables, so its access graph
// must be rebuilt from that subsequence. Repeated variables are preserved, 
// because the access graph is weighted by frequency.
//
// in  : seq = [0, 1, 2, 0, 2], ar_of_var = [0, 1, 0], ar = 0
// out : [0, 2, 0, 2]    vars 0 and 2 belong to AR0; var 1 is dropped
//
// in  : same, ar = 1
// out : [1]
vector<int> reg_subsequence(const vector<int> &seq, const vector<int> &ar_of_var, int ar);

// Cost across all address registers.
//
// seq       : the full access sequence (variable ids in program order)
// ar_of_var : vector of which AR owns each variable, in [0, m.A)
// layouts   : vector of memory orders of each AR's variables
// m         : machine
//
// layouts[ar] = memory order of that AR's variables
//
// Rebuilds each AR's access graph from its own subsequence, sums the per-AR
// SOA costs, and adds `m.A` for the unavoidable initial AR loads.
//
// in  : n_vars = 4, seq = [0, 1, 2, 3, 0, 1], ar_of_var = [0, 0, 1, 1],
//      layouts = [[0, 1], [2, 3]], m.A = 2, m.R = 1
// out : 2
//      AR0: subsequence [0,1,0,1] -> edge (0,1,w=3), layout [0,1] -> soa 0
//      AR1: subsequence [2,3]     -> edge (2,3,w=1), layout [2,3] -> soa 0
//      total = 0 + 0 + A(2) = 2   -- the whole cost is the initial AR loads
int goa_cost(int n_vars, const vector<int> &seq, const vector<int> &ar_of_var,
             const vector<vector<int>> &layouts, const Machine &m);

// Brute-force exact oracle
struct BruteForceResult {
    int cost = 0;                    // provably minimal SOA cost
    vector<int> layout;              // a layout achieving it
    long long layouts_examined = 0;  // total layouts scored excluding mirrored duplicates
    bool completed = false;          // false if n > max_vars
};

// Exhaustively search every distinct layout and return the provable optimum.
//
// n_vars   : number of vertices in the access graph (<= layout.size())
// edges    : weighted access graph, (u, v, weight)
// R        : bundled auto-modify range (AGU's "free" distance)
// max_vars : maximum number of variables to search
// returns  : the lowest cost layout found, and how many layouts were examined
//
// cost(layout.front()) == cost(layout.back()), so only n!/2 distinct layouts
//
// in  : n_vars = 7, edges from Jünger & Mallach Fig. 1, R = 1, max_vars = 11
// out : { cost: 3,
//      layout: [0, 1, 3, 5, 2, 4, 6],
//      layouts_examined: 2520, (7!/2)
//      completed: true }
//
// in  : n_vars = 12, ..., max_vars = 11
// out : { completed: false, other fields unset }
BruteForceResult brute_force_optimal_soa(int n_vars, const EdgeList &edges, int R, int max_vars = 11);

} // namespace agu
