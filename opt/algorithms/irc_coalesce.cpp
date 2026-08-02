// opt/algorithms/irc_coalesce.cpp — George-Appel IRC conservative tests
// and coalescing pass.

#include "opt/algorithms/irc_coalesce.h"

namespace irc {

bool briggs_test(const InterferenceGraph &g, uint16_t u, uint16_t v, int k) {
    std::unordered_set<uint16_t> seen;
    int cnt = 0;
    for (uint16_t n : g.adj_list[u]) {
        if (n == v) continue;
        if (g.degree[n] >= k) { seen.insert(n); cnt++; }
    }
    for (uint16_t n : g.adj_list[v]) {
        if (n == u) continue;
        if (g.degree[n] >= k && !seen.count(n)) cnt++;
    }
    return cnt < k;
}

bool george_test(const InterferenceGraph &g, uint16_t t, uint16_t s, int k) {
    for (uint16_t n : g.adj_list[t]) {
        if (n == s) continue;
        if (g.degree[n] >= k && !g.adj_list[s].count(n)) return false;
    }
    return true;
}

int coalesce_pairs(
    InterferenceGraph &g, 
    UF &uf,
    const std::vector<std::pair<uint16_t, uint16_t>> &copies,
    int k
) {
    int coalesced = 0;
    for (auto [dst, src] : copies) {
        uint16_t u = uf.find(dst), v = uf.find(src);
        if (u == v) { ++coalesced; continue; }          // already coalesced
        if (g.interferes(u, v)) continue;               // constrained

        if (!briggs_test(g, u, v, k) &&
            !george_test(g, u, v, k) &&
            !george_test(g, v, u, k))
            continue; // unsafe — freeze

        uf.unite(u, v);
        uint16_t canon = uf.find(u);
        uint16_t other = (canon == u) ? v : u;

        // Merge edge set of `other` into `canon`.
        for (uint16_t nb : g.adj_list[other]) {
            if (nb == canon) continue;
            g.add_edge(canon, nb);
        }
        // Remove `other` from all neighbour lists and clear it.
        for (uint16_t nb : g.adj_list[other]) {
            g.adj_list[nb].erase(other);
            g.degree[nb]--;
        }
        g.adj_list[other].clear();
        g.degree[other] = 0;
        ++coalesced;
    }
    return coalesced;
}

InterferenceGraph from_adjacency(
    int n, 
    const std::function<std::unordered_set<unsigned>(int)> &adj_of
) {
    InterferenceGraph g(n);
    for (int u = 0; u < n; ++u)
        for (unsigned v : adj_of(u))
            if (v > (unsigned)u)   // add each undirected edge once
                g.add_edge((uint16_t)u, (uint16_t)v);
    return g;
}

} // namespace irc
