// src/algorithms/mwpc.cpp
// Implements the greedy Maximum Weight Path Cover solver declared in
// mwpc.h. See that file for the algorithm and its source.

#include "algorithms/mwpc.h"

#include <algorithm>
#include <functional>
#include <numeric>
#include <utility>

namespace mwpc {

EdgeList build_access_graph(int /*n_nodes*/, const vector<int> &seq)
{
    EdgeWeightList ew; // running weight per undirected pair

    for (int i = 0; i + 1 < (int)seq.size(); ++i)
    {
        int u = seq[i], v = seq[i + 1];
        if (u == v) continue;  // same variable twice needs no address change

        if (u > v) std::swap(u, v);  // canonical (u < v) so a-b and b-a collapse
        ew[{u, v}]++;
    }

    EdgeList edges;
    edges.reserve(ew.size());
    for (auto &[p, w] : ew) edges.emplace_back(p.first, p.second, w);
    return edges;
}

vector<int> solve(int n_nodes, const EdgeList &edges)
{
    if (n_nodes == 0) return {};
    if (edges.empty())
    {
        vector<int> r(n_nodes);
        std::iota(r.begin(), r.end(), 0);  // no preference: identity layout
        return r;
    }

    // Incident weight per node, used only to break ties between equal-weight
    // edges. A tied edge with little weight around it goes first: taking an
    // edge uses up path slots at both endpoints, and endpoints with heavy
    // neighbors need those slots more (Leupers & Marwedel, T(e) < T(e')).
    vector<int> incident(n_nodes, 0);
    for (auto &[u, v, w] : edges)
    {
        incident[u] += w;
        incident[v] += w;
    }

    // Sort edge indices heaviest-first; equal weights take the lower incident sum.
    vector<int> order(edges.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b)
    {
        auto [au, av, aw] = edges[a];
        auto [bu, bv, bw] = edges[b];
        if (aw != bw) return aw > bw;
        return (incident[au] + incident[av]) < (incident[bu] + incident[bv]);
    });

    // Union-find with path halving, tracking which component each node is in
    // so accepting an edge can be rejected when it would close a cycle.
    vector<int> parent(n_nodes);
    std::iota(parent.begin(), parent.end(), 0);
    std::function<int(int)> find = [&](int n) -> int
    {
        while (parent[n] != n)
        {
            parent[n] = parent[parent[n]];  // path halving
            n = parent[n];
        }
        return n;
    };

    // Greedily accept edges in weight order, skipping any that would give a
    // node three neighbors (a path has at most two) or close a cycle.
    vector<int> degree(n_nodes, 0);
    vector<vector<int>> adj(n_nodes);

    for (int ei : order)
    {
        auto [u, v, w] = edges[ei];
        if (degree[u] >= 2 || degree[v] >= 2) continue;  // would branch
        if (find(u) == find(v)) continue;                // would cycle

        parent[find(u)] = find(v);
        degree[u]++;
        degree[v]++;
        adj[u].push_back(v);
        adj[v].push_back(u);
    }

    // Walk each accepted chain from one of its degree-1 endpoints so the
    // result is ordered start-to-end rather than left as an unordered edge set.
    vector<int>  result;
    vector<bool> visited(n_nodes, false);
    result.reserve(n_nodes);

    for (int node = 0; node < n_nodes; ++node)
    {
        if (adj[node].empty()) continue;  // isolated: placed in the pass below
        if (degree[node] >= 2)  continue; // interior node: reached by an endpoint's walk
        if (visited[node])      continue;

        int cur = node, prev = -1;
        while (cur != -1)
        {
            result.push_back(cur);
            visited[cur] = true;

            int nxt = -1;
            for (int nb : adj[cur])
            {
                if (nb != prev) { nxt = nb; break; }
            }
            prev = cur;
            cur  = nxt;
        }
    }

    // Isolated nodes (no edge survived the greedy pass) get an arbitrary slot.
    for (int node = 0; node < n_nodes; ++node)
    {
        if (!visited[node]) result.push_back(node);
    }

    return result;
}

} // namespace mwpc
