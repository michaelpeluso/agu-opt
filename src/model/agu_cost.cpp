// src/model/agu_cost.cpp
// Implements the AGU cost model, which is a simplified version of the
// DSP cost model. It calculates the cost of accessing these variables 
// based on their memory layout derived from the access sequences.

#include "model/agu_cost.h"

#include <algorithm>
#include <cstdlib>
#include <numeric>

using std::vector;

namespace agu {

vector<int> positions_of(int n_vars, const vector<int> &layout) 
{
    vector<int> pos(n_vars, -1);  // mark all variables absent

    for (int slot = 0; slot < (int)layout.size(); ++slot) 
    {
        int v = layout[slot];                     // variable id
        if (v >= 0 && v < n_vars) pos[v] = slot;  // ignore out-of-range ids
    }

    return pos;
}

int soa_cost(int n_vars, const vector<int> &layout, const EdgeList &edges, int R) 
{
    if (n_vars <= 0 || layout.empty()) return 0;

    // flip layout (slots[var]) into pos (vars[slot])
    // position/slot lookup reduced from O(n) to O(1)
    const vector<int> pos = positions_of(n_vars, layout);

    int cost = 0;
    for (const auto &[u, v, w] : edges) 
    {
        if (u < 0 || u >= n_vars || v < 0 || v >= n_vars) continue;  // malformed edges
        if (pos[u] < 0 || pos[v] < 0) continue;                      // variable is absent
        
        int distance = std::abs(pos[u] - pos[v]);  // memory distance between variables
        if (distance > R) cost += w;               // pay the weight when beyond agu's free distance
    }

    return cost;
}

vector<int> reg_subsequence(const vector<int> &seq, const vector<int> &ar_of_var, int ar) 
{
    vector<int> out;
    out.reserve(seq.size());  // upper bound: this AR could own every access

    for (int v : seq) 
    {
        if (
            v >= 0 &&                     // invalid ids
            v < (int)ar_of_var.size() &&  // out-of-bounds
            ar_of_var[v] == ar            // keep only this AR's variables
        )
            out.push_back(v);  // duplicate accesses/frequencies are preserved
    }
    return out;
}

int goa_cost(
    int n_vars, 
    const vector<int> &seq,
    const vector<int> &ar_of_var,
    const vector<vector<int>> &layouts,
    const Machine &m
) {
    if (m.A <= 0) return 0;  // no address registers, so no address arithmetic

    // Stands in for an AR the caller gave no layout for. Static so the
    // reference below always binds to a live object, never a temporary.
    static const vector<int> kNoLayout;

    int cost = 0;
    for (int ar = 0; ar < m.A; ++ar) 
    {
        const vector<int> sub = reg_subsequence(seq, ar_of_var, ar);   // filtered access sequence for this AR
        const EdgeList edges = mwpc::build_access_graph(n_vars, sub);  // per-AR graph

        const bool has_layout = (ar < (int)layouts.size()) && !layouts[ar].empty();  // caller gave a layout for this AR
        const vector<int> &layout = (has_layout) ? layouts[ar] : kNoLayout;          // if no layout, use empty vector
        
        cost += soa_cost(n_vars, layout, edges, m.R);  // SOA cost for this AR
    }

    return cost + m.A;  // unavoidable initial AR loads
}

BruteForceResult brute_force_optimal_soa(int n_vars, const EdgeList &edges, int R, int max_vars) 
{
    BruteForceResult r;

    if (n_vars <= 0) { r.completed = true; return r; }
    if (n_vars > max_vars) return r;  // refuse computation

    // Identity layout [0, 1, ... n-1]. next_permutation() walks lexicographic
    // order, so it must start sorted to enumerate every permutation exactly once.
    vector<int> layout(n_vars);
    std::iota(layout.begin(), layout.end(), 0);  // [0, 1, 2, ..., n-1]

    // identity layout is optimal and skips mirrored
    if (n_vars <= 2) 
    {
        r.cost = soa_cost(n_vars, layout, edges, R);
        r.layout = layout;
        r.layouts_examined = 1;
        r.completed = true;
        return r;
    }

    bool first = true;
    do {
        if (layout.front() > layout.back()) continue;   // visit one of each mirrored pair

        const int c = soa_cost(n_vars, layout, edges, R);
        ++r.layouts_examined;

        if (first || c < r.cost) 
        {
            r.cost = c;
            r.layout = layout;
            first = false;
        }
    } while (std::next_permutation(layout.begin(), layout.end()));

    r.completed = true; // r.cost is exhaustively proven optimal
    return r;
}

} // namespace agu
