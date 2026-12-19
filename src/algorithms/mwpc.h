// src/algorithms/mwpc.h
//
// ABSTRACT
//   Greedy approximation to Maximum Weight Path Cover: given a weighted
//   access graph, find a linear order of the nodes that keeps heavily
//   co-accessed variables adjacent, minimizing how many explicit
//   address-arithmetic instructions a single address register would need
//   (see model/agu_cost.h for how that cost is actually scored).
//
//   Algorithm:
//   1. Compute per-node incident weight totals for tie-breaking.
//   2. Sort edges: highest weight first; ties go to the edge with the LOWER
//      sum of endpoint incident weights (Leupers & Marwedel's tie-break).
//   3. Greedily accept each edge if both endpoints have degree < 2 and
//      they are in different union-find components (no cycles, no branches).
//   4. Walk chains from their degree-1 endpoints to reconstruct ordered paths.
//   5. Append any isolated nodes (degree 0) at the end.
//
//   T(e) = sum of w(e') over edges e' != e sharing an endpoint with e
//        = incident(u) + incident(v) - 2 w(e), for e = (u, v)
//
//   Tied edges have equal w(e), so ranking them by incident(u) + incident(v)
//   is the same as ranking them by T(e).
//
//   References:
//   Liao et al., "Storage Assignment to Decrease Code Size"
//   Leupers & Marwedel, "Algorithms for Address Assignment in DSP Code Generation"

#pragma once

#include <map>
#include <tuple>
#include <vector>

using std::tuple;
using std::vector;

using EdgeList = vector<tuple<int, int, int>>;
using EdgeWeightList = std::map<std::pair<int, int>, int>;

namespace mwpc {

// Build a weighted access graph from an integer access sequence.
//
// n_nodes : number of distinct variable ids -- unused directly, kept for a
//           uniform signature with the rest of the pipeline
// seq     : node ids in [0, n_nodes), in program order
// returns : (u, v, weight) triples, undirected (u < v); weight counts how
//           many times u and v appear consecutively in seq
//
// in  : n_nodes = 3, seq = [0, 1, 2, 0, 2]
// out : [(0, 1, w=1), (0, 2, w=2), (1, 2, w=1)]
EdgeList build_access_graph(int n_nodes, const vector<int> &seq);

// Greedily solve Maximum Weight Path Cover on n_nodes nodes.
//
// n_nodes : 0-based integer node ids in [0, n_nodes)
// edges   : (u, v, weight) -- undirected weighted edges; u != v
// returns : a permutation of all n_nodes node ids, placing highly-weighted
//           consecutive pairs adjacent in memory
//
// in  : n_nodes = 4, edges = [(0, 3, w=9), (1, 2, w=1)]
// out : [0, 3, 1, 2]
//      the heavy edge (0,3) dominates and lands its endpoints adjacent
vector<int> solve(int n_nodes, const EdgeList &edges);

} // namespace mwpc
