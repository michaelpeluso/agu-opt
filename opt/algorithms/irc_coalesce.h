#pragma once
// opt/algorithms/irc_coalesce.h — George-Appel Iterated Register Coalescing
// (George & Appel 1996).  Pure C++17; no LLVM or custom IR dependencies.
//
// Callers build an InterferenceGraph from their own liveness analysis,
// provide a list of copy pairs (dst, src), and call coalesce_pairs().
// The returned UF encodes equivalence classes; callers remap their value
// representations through uf.find().
//
// Conservative tests:
//   Briggs — safe to coalesce u+v if the merged node has < k high-degree neighbours.
//   George — safe to merge t into s if every high-degree neighbour of t is
//            already adjacent to s (asymmetric; callers should try both directions).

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

    explicit UF(int n) : parent(n), rank(n, 0) {
        std::iota(parent.begin(), parent.end(), uint16_t(0));
    }

    uint16_t find(uint16_t x) {
        while (parent[x] != x) { 
            parent[x] = parent[parent[x]]; 
            x = parent[x];
        }
        return x;
    }

    bool unite(uint16_t a, uint16_t b) {
        a = find(a); b = find(b);
        if (a == b) return false;
        if (rank[a] < rank[b]) std::swap(a, b);
        parent[b] = a;
        if (rank[a] == rank[b]) rank[a]++;
        return true;
    }
};

// ── Interference Graph ────────────────────────────────────────────────────────

struct AdjPair {
    uint16_t u, v; // invariant: u <= v
    bool operator==(const AdjPair &o) const { return u == o.u && v == o.v; }
};

struct AdjPairHash {
    std::size_t operator()(const AdjPair &p) const {
        return std::hash<uint32_t>()((uint32_t(p.u) << 16) | p.v);
    }
};

struct InterferenceGraph {
    int num_nodes = 0;
    std::vector<int> degree;
    std::vector<std::unordered_set<uint16_t>> adj_list;
    std::unordered_set<AdjPair, AdjPairHash>  adj_set;

    explicit InterferenceGraph(int n) : num_nodes(n), degree(n, 0), adj_list(n) {}

    bool interferes(uint16_t u, uint16_t v) const {
        return adj_set.count({std::min(u, v), std::max(u, v)}) > 0;
    }

    // Add interference edge between u and v (no-op if already present).
    void add_edge(uint16_t u, uint16_t v) {
        AdjPair p{std::min(u, v), std::max(u, v)};
        if (!adj_set.insert(p).second) return;
        adj_list[u].insert(v); adj_list[v].insert(u);
        degree[u]++; degree[v]++;
    }
};

// ── Conservative coalescing tests ────────────────────────────────────────────

// Briggs: count nodes that would be high-degree (>= k) in adj(u) ∪ adj(v).
// Safe to coalesce if that count < k.
bool briggs_test(const InterferenceGraph &g, uint16_t u, uint16_t v, int k);

// George: coalescing t into s is safe if every high-degree (>= k) neighbour
// of t is already adjacent to s.  Asymmetric; callers must try both directions.
bool george_test(const InterferenceGraph &g, uint16_t t, uint16_t s, int k);

// ── Coalescing pass ───────────────────────────────────────────────────────────

// Attempt to coalesce each (dst, src) copy pair.  For each pair that passes
// Briggs or George, unifies them in `uf` and merges their edge sets in `g`.
// Returns the number of successful coalesces.
int coalesce_pairs(InterferenceGraph &g, UF &uf,
                   const std::vector<std::pair<uint16_t, uint16_t>> &copies,
                   int k);

// ── Graph construction from an external adjacency source ────────────────────
//
// Builds an InterferenceGraph from an already-built adjacency structure
// (e.g. cb::IGNode's own `adj` sets, from a CB interference graph built
// elsewhere in opt/algorithms/cb_coloring.h) — keeps the dedup-and-add-edge
// loop in one place instead of every caller hand-rolling it.
// `adj_of(i)` returns node i's neighbour set.
InterferenceGraph from_adjacency(
    int n, const std::function<std::unordered_set<unsigned>(int)> &adj_of);

} // namespace irc
