// opt/algorithms/mwpc.h — Maximum Weight Path Cover (greedy)
//
// Greedy algorithm:
//   1. Compute per-node incident weight totals for tie-breaking.
//   2. Sort edges: highest weight first; ties broken by sum of endpoint
//      incident weights (same as Python sort_key).
//   3. Greedily accept each edge if both endpoints have degree < 2 and
//      they are in different union-find components (no cycles, no branches).
//   4. Walk chains from their degree-1 endpoints to reconstruct ordered paths.
//   5. Append any isolated nodes (degree 0) at the end.
//
// Reference: CS 6291 HW4 Extra Credit, build_mwpc() in hw4_ec.py.

#pragma once

#include <tuple>
#include <vector>
#include <map>

using std::vector;
using std::tuple;

using EdgeList = vector<tuple<int,int,int>>;
using EdgeWeightList = std::map<std::pair<int,int>, int>;

namespace mwpc {

// Build a weighted edge list from an integer access sequence.
//
// seq     : node indices in [0, n_nodes), in program order (the access
//           sequence produced by scanning loads/stores or machine operands).
// Returns : (u, v, weight) triples — undirected (u < v), weight > 0.
//           Empty if fewer than two distinct consecutive nodes exist.
//
// Mirrors hw4_ec.py :: build_access_graph(), adapted for integer node ids.
EdgeList build_access_graph(int n_nodes, const vector<int> &seq);

// Solve the Maximum Weight Path Cover problem on n_nodes nodes.
//
// nodes   : 0-based integers in [0, n_nodes).
// edges   : (u, v, weight) — undirected weighted edges; u != v.
//
// Returns a permutation of all n_nodes node indices such that
// highly-weighted consecutive pairs appear adjacent in memory,
// maximising the total weight of edges along paths in the cover.
vector<int> solve(int n_nodes, const EdgeList &edges);

} // namespace mwpc
