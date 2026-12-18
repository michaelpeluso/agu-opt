// src/algorithms/irc_coalesce.h
//
// ABSTRACT
//   Conservative register coalescing: decides which copy-related interference
//   graph nodes can be merged without risking a spill that would not have
//   happened otherwise. Callers build an InterferenceGraph from their own
//   liveness analysis, supply a list of copy pairs (dst, src), and call
//   coalesce_pairs(). The returned UF encodes equivalence classes; callers
//   remap their value representations through uf.find().
//
//   Conservative tests:
//   Briggs -- safe to coalesce u+v if the merged node has < k high-degree
//            neighbors.
//   George -- safe to merge t into s if every high-degree neighbor of t is
//            already adjacent to s (asymmetric; callers should try both
//            directions before giving up on a pair).
//
//   References:
//   George & Appel, "Iterated Register Coalescing"

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <numeric>
#include <unordered_set>
#include <utility>
#include <vector>

namespace irc {

// ── Union-Find with path compression and union-by-rank ───────────────────────

struct UF {
    std::vector<uint16_t> parent;
    std::vector<uint8_t>  rank;

    explicit UF(int n) : parent(n), rank(n, 0)
    {
        std::iota(parent.begin(), parent.end(), uint16_t(0));
    }

    uint16_t find(uint16_t x)
    {
        while (parent[x] != x)
        {
            parent[x] = parent[parent[x]];  // path halving
            x = parent[x];
        }
        return x;
    }

    bool unite(uint16_t a, uint16_t b)
    {
        a = find(a); b = find(b);
        if (a == b) return false;

        if (rank[a] < rank[b]) std::swap(a, b);
        parent[b] = a;
        if (rank[a] == rank[b]) rank[a]++;
        return true;
    }
};

// ── Interference graph ────────────────────────────────────────────────────────

struct AdjPair {
    uint16_t u, v;  // invariant: u <= v
    bool operator==(const AdjPair &o) const { return u == o.u && v == o.v; }
};

struct AdjPairHash {
    std::size_t operator()(const AdjPair &p) const
    {
        return std::hash<uint32_t>()((uint32_t(p.u) << 16) | p.v);
    }
};

struct InterferenceGraph {
    int num_nodes = 0;
    std::vector<int> degree;
    std::vector<std::unordered_set<uint16_t>> adj_list;
    std::unordered_set<AdjPair, AdjPairHash>  adj_set;

    explicit InterferenceGraph(int n) : num_nodes(n), degree(n, 0), adj_list(n) {}

    bool interferes(uint16_t u, uint16_t v) const
    {
        return adj_set.count({std::min(u, v), std::max(u, v)}) > 0;
    }

    // Add an interference edge between u and v (no-op if already present).
    void add_edge(uint16_t u, uint16_t v)
    {
        AdjPair p{std::min(u, v), std::max(u, v)};
        if (!adj_set.insert(p).second) return;  // already an edge

        adj_list[u].insert(v); adj_list[v].insert(u);
        degree[u]++; degree[v]++;
    }
};

// ── Conservative coalescing tests ────────────────────────────────────────────

// Briggs' test: safe to coalesce u and v if the union of their neighbors has
// fewer than k members whose degree is already >= k.
//
// g : interference graph
// u, v : the two nodes to test merging
// k : number of available colors (registers)
// returns : true if merging u and v is provably safe
//
// in  : u=0, v=1, k=4, with edges (0,2) and (1,2) -- 2 is u and v's only
//      shared low-degree neighbor
// out : true
bool briggs_test(const InterferenceGraph &g, uint16_t u, uint16_t v, int k);

// George's test: safe to merge t into s if every high-degree (>= k) neighbor
// of t already interferes with s. Asymmetric in its arguments -- callers
// should try george_test(g, t, s, k) and george_test(g, s, t, k) before
// concluding a pair cannot be merged.
//
// g : interference graph
// t : the node being absorbed
// s : the node t would be merged into
// k : number of available colors (registers)
// returns : true if merging t into s is provably safe
//
// in  : t=0, s=1, k=4, with edges (0,2) and (1,2) -- t's one neighbor
//      already interferes with s
// out : true
bool george_test(const InterferenceGraph &g, uint16_t t, uint16_t s, int k);

// ── Coalescing pass ───────────────────────────────────────────────────────────

// Attempt to coalesce each (dst, src) copy pair. For each pair that passes
// Briggs or either direction of George, unifies them in `uf` and merges
// their edge sets in `g`. Interfering pairs and pairs that fail every test
// are left frozen -- neither an error nor a partial merge.
//
// g : interference graph, updated in place for each successful merge
// uf : union-find, updated in place
// copies : (dst, src) pairs to attempt, in order
// k : number of available colors (registers)
// returns : the number of pairs that were merged (including pairs already
//          in the same class)
//
// in  : copies = [(0, 1)], k=4, with edges (0,2) and (1,2) -- passes Briggs
// out : 1, and uf.find(0) == uf.find(1) afterward
int coalesce_pairs(InterferenceGraph &g, UF &uf,
                   const std::vector<std::pair<uint16_t, uint16_t>> &copies,
                   int k);

// ── Graph construction from an external adjacency source ────────────────────

// Builds an InterferenceGraph from an already-built adjacency structure
// (e.g. cb::IGNode's own `adj` sets from cb_coloring.h) -- keeps the
// dedup-and-add-edge loop in one place instead of every caller hand-rolling it.
//
// n : number of nodes
// adj_of : adj_of(i) returns node i's neighbor set
// returns : an InterferenceGraph with the same edges as the source structure
InterferenceGraph from_adjacency(
    int n, const std::function<std::unordered_set<unsigned>(int)> &adj_of);

} // namespace irc
