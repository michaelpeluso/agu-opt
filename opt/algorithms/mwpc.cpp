// opt/algorithms/mwpc.cpp — Maximum Weight Path Cover (greedy)
//
// Direct C++ port of hw4_ec.py :: build_mwpc().
// This is a greedy approximation: it builds a high-weight set of disjoint
// paths by accepting edges in sorted order under degree/cycle constraints.
// See mwpc.h for the full algorithm description.

#include "opt/algorithms/mwpc.h"

#include <algorithm>
#include <functional>
#include <numeric>
#include <utility>

namespace mwpc {

// ---------------------------------------------------------------------------
// build_access_graph()
// ---------------------------------------------------------------------------
EdgeList build_access_graph(int /*n_nodes*/, const vector<int> &seq) {
    EdgeWeightList ew; // map of consecutive co-accesses
    for (int i = 0; i + 1 < (int)seq.size(); ++i) {
        int u = seq[i], v = seq[i + 1];
        if (u == v) continue;
        // sort undirected edge keys to avoid flipped duplicates
        if (u > v) std::swap(u, v);
        ew[{u, v}]++;
    }
    EdgeList edges;
    edges.reserve(ew.size());
    for (auto &[p, w] : ew) edges.emplace_back(p.first, p.second, w);
    return edges;
}

vector<int> solve(int n_nodes, const EdgeList &edges) {
    // no nodes or no edges
    if (n_nodes == 0) return {};
    if (edges.empty()) {
        vector<int> r(n_nodes);
        std::iota(r.begin(), r.end(), 0);
        return r;
    }

    // ── Step 1 ────────────────────────────────────────────────────────────────
    // Compute incident weight totals for tie-breaking
    // incident weight = sum of all weighted connections connected to this node
    // tie goes to the edge whose endpoints have higher total incident weight
    vector<int> incident(n_nodes, 0);
    for (auto &[u, v, w] : edges) {
        incident[u] += w;
        incident[v] += w;
    }

    // ── Step 2 ────────────────────────────────────────────────────────────────
    // Sort edge indices with highest weight first
    vector<int> order(edges.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        auto [au, av, aw] = edges[a];
        auto [bu, bv, bw] = edges[b];
        if (aw != bw) return aw > bw;
        return (incident[au] + incident[av]) > (incident[bu] + incident[bv]);
    });

    // ── Step 3 ────────────────────────────────────────────────────────────────
    // Union-find with path-halving
    vector<int> parent(n_nodes);
    std::iota(parent.begin(), parent.end(), 0); // each node is its own component initially
    std::function<int(int)> find = [&](int n) -> int {
        // Iterative find
        while (parent[n] != n) {
            parent[n] = parent[parent[n]]; // path halving
            n = parent[n];
        }
        return n;
    };

    // ── Step 4 ────────────────────────────────────────────────────────────────
    // Greedily accept edges that neither create a branch (degree >= 2) nor a cycle
    vector<int> degree(n_nodes, 0);
    vector<vector<int>> adj(n_nodes);

    for (int ei : order) {
        auto [u, v, w] = edges[ei];
        if (degree[u] >= 2 || degree[v] >= 2) continue; // would branch
        if (find(u) == find(v)) continue;               // would cycle
        parent[find(u)] = find(v);                      // merge components
        degree[u]++;
        degree[v]++;
        adj[u].push_back(v);
        adj[v].push_back(u);
    }

    // ── Step 5 ────────────────────────────────────────────────────────────────
    // Emit each selected path by walking from degree-1 endpoints
    vector<int>  result;
    vector<bool> visited(n_nodes, false);
    result.reserve(n_nodes);

    for (int node = 0; node < n_nodes; ++node) {
        if (adj[node].empty())  continue; // isolated node
        if (degree[node] >= 2)  continue; // interior node
        if (visited[node])      continue;

        // walk the chain from endpoint
        int cur = node, prev = -1;
        while (cur != -1) {
            result.push_back(cur);
            visited[cur] = true;
            // pick the next neighbor
            int nxt = -1;
            for (int nb : adj[cur]) {
                if (nb != prev) { nxt = nb; break; }
            }
            prev = cur;
            cur  = nxt;
        }
    }

    // ── Step 6 ────────────────────────────────────────────────────────────────
    // Append isolated nodes / any remaining unvisited nodes.
    for (int node = 0; node < n_nodes; ++node) {
        if (!visited[node])
            result.push_back(node);
    }

    return result;
}

} // namespace mwpc
