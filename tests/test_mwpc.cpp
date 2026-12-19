// tests/test_mwpc.cpp
// Correctness cases for the access graph and greedy path cover
// (src/algorithms/mwpc.h -- Liao et al., "Storage Assignment to Decrease Code Size").

#include "test_harness.h"
#include "algorithms/mwpc.h"
#include "model/agu_cost.h"

#include <algorithm>

namespace {

// Look up an undirected edge's weight; 0 when the edge is absent.
int weight_of(const EdgeList &edges, int x, int y) 
{
    if (x > y) std::swap(x, y);
    for (const auto &[u, v, w] : edges) 
    {
        if (u == x && v == y) return w;
    }
    return 0;
}

// A permutation must contain every variable exactly once.
bool is_permutation_of(int n, const std::vector<int> &layout) 
{
    if ((int)layout.size() != n) return false;

    std::vector<bool> seen(n, false);
    for (int v : layout) 
    {
        if (v < 0 || v >= n || seen[v]) return false;
        seen[v] = true;
    }
    return true;
}

} // namespace

// ── build_access_graph ────────────────────────────────────────────────────────

TEST(mwpc, access_graph_matches_the_paper_figure) 
{
    // Junger & Mallach Fig. 1 sequence: a b c g c f c e c c f d
    // Their Fig. 2 shows the resulting access graph.
    enum { a = 0, b = 1, c = 2, d = 3, e = 4, f = 5, g = 6, N = 7 };
    const std::vector<int> seq = {a, b, c, g, c, f, c, e, c, c, f, d};

    const EdgeList edges = mwpc::build_access_graph(N, seq);

    CHECK_EQ(weight_of(edges, a, b), 1);
    CHECK_EQ(weight_of(edges, b, c), 1);
    CHECK_EQ(weight_of(edges, c, g), 2);
    CHECK_EQ(weight_of(edges, c, f), 3);
    CHECK_EQ(weight_of(edges, c, e), 2);
    CHECK_EQ(weight_of(edges, d, f), 1);
    CHECK_EQ(edges.size(), (size_t)6);  // and nothing else
}

TEST(mwpc, access_graph_counts_repeated_adjacency) 
{
    // 0 and 1 are adjacent three times: (0,1), (1,0), (0,1).
    const EdgeList edges = mwpc::build_access_graph(2, {0, 1, 0, 1});
    CHECK_EQ(edges.size(), (size_t)1);
    CHECK_EQ(weight_of(edges, 0, 1), 3);
}

TEST(mwpc, access_graph_skips_self_adjacency) 
{
    // Consecutive accesses to the same variable need no address change at all.
    const EdgeList edges = mwpc::build_access_graph(2, {0, 0, 0, 1});
    CHECK_EQ(edges.size(), (size_t)1);
    CHECK_EQ(weight_of(edges, 0, 1), 1);
}

TEST(mwpc, access_graph_is_empty_for_degenerate_sequences) 
{
    CHECK_EQ(mwpc::build_access_graph(3, {}).size(), (size_t)0);
    CHECK_EQ(mwpc::build_access_graph(3, {1}).size(), (size_t)0);
}

// ── solve ─────────────────────────────────────────────────────────────────────

TEST(mwpc, solve_returns_a_full_permutation) 
{
    enum { N = 7 };
    const std::vector<int> seq = {0, 1, 2, 6, 2, 5, 2, 4, 2, 2, 5, 3};
    const std::vector<int> layout = mwpc::solve(N, mwpc::build_access_graph(N, seq));

    CHECK(is_permutation_of(N, layout));
}

TEST(mwpc, solve_places_isolated_variables_without_dropping_them) 
{
    // Vars 2 and 3 appear in no edge; they must still occupy a slot.
    const EdgeList edges = {{0, 1, 5}};
    const std::vector<int> layout = mwpc::solve(4, edges);

    CHECK(is_permutation_of(4, layout));
}

TEST(mwpc, solve_with_no_edges_is_the_identity_layout) 
{
    CHECK_VEC(mwpc::solve(4, {}), {0, 1, 2, 3});
}

TEST(mwpc, solve_puts_the_heaviest_edge_adjacent) 
{
    // A single dominant edge must end up covered: greedy takes the heaviest
    // edge first, and nothing else competes for those two endpoints.
    const EdgeList edges = {{0, 3, 9}, {1, 2, 1}};
    const std::vector<int> layout = mwpc::solve(4, edges);

    const std::vector<int> pos = agu::positions_of(4, layout);
    CHECK_EQ(std::abs(pos[0] - pos[3]), 1);
}

TEST(mwpc, solve_beats_the_unoptimized_layout_on_the_paper_example) 
{
    // Order of first use is the naive baseline the paper compares against.
    enum { a = 0, b = 1, c = 2, d = 3, e = 4, f = 5, g = 6, N = 7 };
    const std::vector<int> seq = {a, b, c, g, c, f, c, e, c, c, f, d};
    const EdgeList edges = mwpc::build_access_graph(N, seq);

    const int naive  = agu::soa_cost(N, {a, b, c, g, f, e, d}, edges, 1);
    const int greedy = agu::soa_cost(N, mwpc::solve(N, edges), edges, 1);

    CHECK_EQ(naive, 6);
    CHECK(greedy < naive);
}

TEST(mwpc, solve_breaks_ties_toward_less_weight_around_the_edge)
{
    // Edges 0-1 (2), 0-3, 1-2, 1-3 (1 each). Around the weight-1 ties,
    // T(1-3) = 4 but T(0-3) = T(1-2) = 3. Taking 1-3 first fills both of
    // node 1's path slots and strands 2 (cost 2); Leupers & Marwedel take the
    // lower T first and reach the path 3 0 1 2 (cost 1, the optimum).
    const std::vector<int> seq = {2, 1, 0, 1, 3, 0};
    const EdgeList edges = mwpc::build_access_graph(4, seq);

    CHECK_EQ(agu::soa_cost(4, mwpc::solve(4, edges), edges, 1), 1);
    CHECK_EQ(agu::brute_force_optimal_soa(4, edges, 1, 8).cost, 1);
}
