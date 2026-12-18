// bench/bench.cpp
// Measures the algorithms in src/ against exact answers on synthetic inputs:
// greedy path cover against the brute-force SOA oracle, coloring and
// coalescing against their correctness invariants, and Sethi-Ullman flipping
// against the best label any legal flip could reach. Every input comes from
// one fixed seed, so each run prints the same numbers. The inputs are random,
// not taken from real programs. A full run takes about three minutes.

#include "algorithms/cb_coloring.h"
#include "algorithms/irc_coalesce.h"
#include "algorithms/mwpc.h"
#include "algorithms/sethi_ullman.h"
#include "model/agu_cost.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <stack>
#include <unordered_set>

using std::vector;

namespace {

using Clock = std::chrono::steady_clock;

// One generator shared by every experiment, in a fixed call order. Reordering
// or removing an experiment changes the inputs of every one after it.
std::mt19937 rng(6291);

int rnd(int n) { return (int)(rng() % n); }

double micros(Clock::time_point a, Clock::time_point b)
{
    return std::chrono::duration<double, std::micro>(b - a).count();
}

// Order-of-first-use layout, the unoptimized baseline the papers compare against.
vector<int> first_use_layout(int n_vars, const vector<int> &seq)
{
    vector<int> layout;
    vector<bool> seen(n_vars, false);

    for (int v : seq)
    {
        if (!seen[v]) { seen[v] = true; layout.push_back(v); }
    }
    for (int v = 0; v < n_vars; ++v)
    {
        if (!seen[v]) layout.push_back(v);  // never accessed, placed last
    }

    return layout;
}

// Minimum Linear Arrangement cost: every edge pays its weight per slot of distance.
int minla_cost(int n_vars, const vector<int> &layout, const EdgeList &edges)
{
    const vector<int> pos = agu::positions_of(n_vars, layout);

    int cost = 0;
    for (const auto &[u, v, w] : edges) cost += w * std::abs(pos[u] - pos[v]);

    return cost;
}

// Totals across every SOA run, printed once at the end.
struct SoaTotals {
    long long first_use = 0;
    long long greedy = 0;
    long long optimal = 0;
    long long instances = 0;
    long long greedy_optimal = 0;
    long long layouts = 0;
};

SoaTotals soa_totals;

// Greedy path cover against the exhaustive oracle on random access sequences.
void soa_experiment(int n_vars, int seq_len, int count, bool in_totals)
{
    long first_use = 0, greedy = 0, optimal = 0;
    int hits = 0, beats_oracle = 0;
    double greedy_us = 0, brute_us = 0;
    long long layouts = 0;

    for (int i = 0; i < count; ++i)
    {
        vector<int> seq(seq_len);
        for (int &v : seq) v = rnd(n_vars);

        const EdgeList edges = mwpc::build_access_graph(n_vars, seq);

        const auto t0 = Clock::now();
        const vector<int> layout = mwpc::solve(n_vars, edges);
        const auto t1 = Clock::now();
        const agu::BruteForceResult r = agu::brute_force_optimal_soa(n_vars, edges, 1, 13);
        const auto t2 = Clock::now();

        const int g = agu::soa_cost(n_vars, layout, edges, 1);
        greedy_us += micros(t0, t1);
        brute_us += micros(t1, t2);
        layouts = r.layouts_examined;

        first_use += agu::soa_cost(n_vars, first_use_layout(n_vars, seq), edges, 1);
        greedy += g;
        optimal += r.cost;
        hits += (g == r.cost);
        beats_oracle += (g < r.cost);  // must stay 0: the oracle is exact
    }

    std::printf(
        "n=%2d len=%2d inst=%4d | first-use %6ld greedy %6ld optimal %6ld | "
        "gap %.2f%% vs first-use -%.1f%% | greedy optimal %d/%d beats oracle %d | "
        "greedy %.2fus brute %.0fus layouts %lld\n",
        n_vars, seq_len, count, first_use, greedy, optimal,
        100.0 * (greedy - optimal) / optimal, 100.0 * (first_use - greedy) / first_use,
        hits, count, beats_oracle, greedy_us / count, brute_us / count, layouts);
    std::fflush(stdout);

    if (!in_totals) return;

    soa_totals.first_use += first_use;
    soa_totals.greedy += greedy;
    soa_totals.optimal += optimal;
    soa_totals.instances += count;
    soa_totals.greedy_optimal += hits;
    soa_totals.layouts += layouts * count;
}

// Does an exact MinLA layout also minimize the flat cost the model charges?
void minla_experiment()
{
    const int n_vars = 7, count = 300;
    int worse = 0;
    long minla_total = 0, optimal_total = 0;

    for (int i = 0; i < count; ++i)
    {
        vector<int> seq(21);
        for (int &v : seq) v = rnd(n_vars);

        const EdgeList edges = mwpc::build_access_graph(n_vars, seq);

        vector<int> layout(n_vars);
        for (int j = 0; j < n_vars; ++j) layout[j] = j;

        // Among MinLA-optimal layouts keep the best flat cost, so MinLA gets every tie.
        int best_minla = 1 << 30, flat_of_minla = 1 << 30, flat_optimal = 1 << 30;
        do {
            const int m = minla_cost(n_vars, layout, edges);
            const int f = agu::soa_cost(n_vars, layout, edges, 1);

            if (m < best_minla) { best_minla = m; flat_of_minla = f; }
            else if (m == best_minla) flat_of_minla = std::min(flat_of_minla, f);

            flat_optimal = std::min(flat_optimal, f);
        } while (std::next_permutation(layout.begin(), layout.end()));

        worse += (flat_of_minla > flat_optimal);
        minla_total += flat_of_minla;
        optimal_total += flat_optimal;
    }

    std::printf(
        "MinLA layouts are suboptimal under flat cost in %d/%d instances (cost %ld vs %ld)\n",
        worse, count, minla_total, optimal_total);
}

// Optimistic coloring on random interference graphs; every coloring must be legal.
long long color_graphs = 0, color_invalid = 0;

void color_experiment(int n_nodes, double p, int k, int count)
{
    long candidates = 0, spills = 0;
    int with_candidates = 0, rescued = 0, invalid = 0;

    for (int t = 0; t < count; ++t)
    {
        vector<vector<char>> adj(n_nodes, vector<char>(n_nodes, 0));
        for (int i = 0; i < n_nodes; ++i)
        {
            for (int j = i + 1; j < n_nodes; ++j)
                adj[i][j] = adj[j][i] = (rng() / 4294967296.0) < p;
        }

        vector<cb::IGNode> nodes = cb::build_interference_graph(
            n_nodes, [&](int i, int j) { return adj[i][j] != 0; });

        std::stack<unsigned> stk;
        cb::simplify_and_push(nodes, stk, [&](unsigned) { return (unsigned)k; });

        vector<int> color(n_nodes, -1);
        const auto try_color = [&](unsigned i)
        {
            vector<char> taken(k, 0);
            for (unsigned nb : nodes[i].adj)
            {
                if (color[nb] >= 0) taken[color[nb]] = 1;
            }
            for (int c = 0; c < k; ++c)
            {
                if (!taken[c]) { color[i] = c; return true; }
            }
            return false;
        };
        const int s = cb::select_and_assign(nodes, stk, try_color, [](unsigned) {});

        int c = 0;
        for (const cb::IGNode &nd : nodes) c += nd.spill_cand;

        for (int i = 0; i < n_nodes; ++i)
        {
            for (int j = 0; j < i; ++j)
            {
                if (adj[i][j] && color[i] >= 0 && color[i] == color[j]) ++invalid;  // two neighbors share a register
            }
        }

        candidates += c;
        spills += s;
        with_candidates += (c > 0);
        rescued += (c > 0 && s == 0);
    }

    std::printf(
        "color n=%d p=%.2f k=%d graphs=%d | spill candidates %ld, spills %ld (recovered %.1f%%) | "
        "graphs with candidates %d, rescued to 0 spills %d | invalid edges %d\n",
        n_nodes, p, k, count, candidates, spills,
        candidates ? 100.0 * (candidates - spills) / candidates : 0.0,
        with_candidates, rescued, invalid);

    color_graphs += count;
    color_invalid += invalid;
}

// True when repeatedly removing nodes of degree < k empties the graph. Takes a
// copy because removal edits the adjacency sets.
bool greedy_k_colorable(vector<std::unordered_set<uint16_t>> adj, int k)
{
    const int n = (int)adj.size();
    vector<char> removed(n, 0);
    int left = n;

    bool changed = true;
    while (changed)
    {
        changed = false;
        for (int i = 0; i < n; ++i)
        {
            if (removed[i] || (int)adj[i].size() >= k) continue;

            removed[i] = 1;
            --left;
            changed = true;
            for (uint16_t nb : adj[i]) adj[nb].erase((uint16_t)i);
            adj[i].clear();
        }
    }

    return left == 0;
}

// Conservative coalescing must never make a greedily k-colorable graph uncolorable.
long long coalesce_graphs = 0, coalesce_violations = 0;

void coalesce_experiment()
{
    int used = 0, broke = 0, degree_mismatch = 0, merged_interfering = 0;
    long tried = 0, merged = 0;

    while (used < 2000)
    {
        const int n = 30, k = 6;
        irc::InterferenceGraph g(n);
        for (int i = 0; i < n; ++i)
        {
            for (int j = i + 1; j < n; ++j)
            {
                if (rnd(100) < 22) g.add_edge(i, j);
            }
        }
        if (!greedy_k_colorable(g.adj_list, k)) continue;  // only start from colorable graphs

        const auto original = g.adj_set;
        ++used;

        vector<std::pair<uint16_t, uint16_t>> copies;
        for (int i = 0; i < 15; ++i)
        {
            const int a = rnd(n), b = rnd(n);
            if (a != b && !g.interferes(a, b)) copies.push_back({(uint16_t)a, (uint16_t)b});
        }

        irc::UF uf(n);
        tried += copies.size();
        merged += irc::coalesce_pairs(g, uf, copies, k);

        broke += !greedy_k_colorable(g.adj_list, k);
        for (int i = 0; i < n; ++i) degree_mismatch += (g.degree[i] != (int)g.adj_list[i].size());
        for (const irc::AdjPair &p : original) merged_interfering += (uf.find(p.u) == uf.find(p.v));
    }

    std::printf(
        "coalesce graphs=%d copies %ld merged %ld (%.1f%%) | lost colorability %d | "
        "degree mismatches %d | interfering pairs merged %d\n",
        used, tried, merged, 100.0 * merged / tried, broke, degree_mismatch, merged_interfering);

    coalesce_graphs += used;
    coalesce_violations += broke + degree_mismatch + merged_interfering;
}

// Random expression tree with `leaves` leaves. Returns the root's arena index.
int random_tree(vector<su::Node> &arena, int leaves)
{
    if (leaves == 1)
    {
        arena.push_back(su::make_leaf_reg(0));
        return (int)arena.size() - 1;
    }

    const int left_leaves = 1 + rnd(leaves - 1);
    const int x = random_tree(arena, left_leaves);
    const int y = random_tree(arena, leaves - left_leaves);
    arena.push_back(su::make_inner(0, rnd(2), x, y));  // commutative half the time

    return (int)arena.size() - 1;
}

// Lowest label any combination of legal flips can reach. A child's best label
// never hurts its parent, so each subtree can be minimized on its own.
int best_label(const vector<su::Node> &arena, int idx, bool is_left)
{
    if (su::nd_is_leaf(arena[idx])) return is_left ? 1 : 0;

    const auto combine = [](int l, int r) { return (l == r) ? l + 1 : std::max(l, r); };
    const int x = su::nd_left(arena[idx]), y = su::nd_right(arena[idx]);

    int label = combine(best_label(arena, x, true), best_label(arena, y, false));
    if (su::nd_flag(arena[idx]))
        label = std::min(label, combine(best_label(arena, y, true), best_label(arena, x, false)));

    return label;
}

long long su_trees = 0, su_suboptimal = 0;

void sethi_ullman_experiment()
{
    const int count = 10000;
    int improved = 0, suboptimal = 0;

    for (int i = 0; i < count; ++i)
    {
        vector<su::Node> arena;
        const int root = random_tree(arena, 8);

        const int before = su::su_label(root, true, arena);
        const int best = best_label(arena, root, true);
        su::flip_commutative(root, arena);
        const int after = su::su_label(root, true, arena);

        improved += (after < before);
        suboptimal += (after > best);
    }

    std::printf(
        "sethi-ullman random 8-leaf trees %d | flip lowered the label %d | missed the best label %d\n",
        count, improved, suboptimal);

    su_trees += count;
    su_suboptimal += suboptimal;
}

} // namespace

int main()
{
    // Jünger & Mallach Fig. 1: a b c g c f c e c c f d
    const vector<int> jm = {0, 1, 2, 6, 2, 5, 2, 4, 2, 2, 5, 3};
    const EdgeList jm_edges = mwpc::build_access_graph(7, jm);
    std::printf(
        "Junger & Mallach Fig. 1 | first-use %d greedy %d optimal %d\n",
        agu::soa_cost(7, first_use_layout(7, jm), jm_edges, 1),
        agu::soa_cost(7, mwpc::solve(7, jm_edges), jm_edges, 1),
        agu::brute_force_optimal_soa(7, jm_edges, 1).cost);

    sethi_ullman_experiment();
    minla_experiment();
    coalesce_experiment();
    for (int k : {4, 8})
    {
        for (double p : {0.1, 0.2, 0.3}) color_experiment(40, p, k, 1000);
    }

    for (int factor : {3, 5})
    {
        soa_experiment(7, 7 * factor, 1000, true);
        soa_experiment(8, 8 * factor, 1000, true);
        soa_experiment(9, 9 * factor, 1000, true);
        soa_experiment(10, 10 * factor, 200, true);
        soa_experiment(11, 11 * factor, 10, true);
    }
    soa_experiment(12, 36, 1, false);  // a single timing point past the n <= 11 range

    const SoaTotals &t = soa_totals;
    std::printf(
        "\nSUMMARY (n = 7..11)\n"
        "  instances %lld, layouts scored by brute force %lld\n"
        "  greedy above optimal %.2f%%, greedy exactly optimal %.1f%%, greedy below first-use %.1f%%\n"
        "  randomized checks %lld (coloring %lld, coalescing %lld, sethi-ullman %lld), violations %lld\n",
        t.instances, t.layouts,
        100.0 * (t.greedy - t.optimal) / t.optimal,
        100.0 * t.greedy_optimal / t.instances,
        100.0 * (t.first_use - t.greedy) / t.first_use,
        color_graphs + coalesce_graphs + su_trees, color_graphs, coalesce_graphs, su_trees,
        color_invalid + coalesce_violations + su_suboptimal);

    return 0;
}
