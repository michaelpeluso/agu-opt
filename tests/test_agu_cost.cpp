// tests/test_agu_cost.cpp
// Correctness cases for the AGU cost model (src/model/agu_cost.h).
//
// The headline case reproduces the worked example in Junger & Mallach Fig. 1:
// the paper states its order-of-first-use layout costs six explicit address
// arithmetic instructions and that an optimized layout needs three fewer.

#include "test_harness.h"
#include "model/agu_cost.h"

using std::vector;

namespace {

// Junger & Mallach Fig. 1:
//   c = a + b;  
//   f = g - c;  
//   c = c - e;  
//   d = c * f;
enum { a = 0, b = 1, c = 2, d = 3, e = 4, f = 5, g = 6, JM_N = 7 };

const vector<int> jm_sequence = {a, b, c, g, c, f, c, e, c, c, f, d};

EdgeList jm_edges() 
{
    return mwpc::build_access_graph(JM_N, jm_sequence);
}

} // namespace

// positions_of()

TEST(agu_cost, positions_of_inverts_the_permutation) 
{
    CHECK_VEC(agu::positions_of(4, {2, 0, 3, 1}), {1, 3, 0, 2});
}

TEST(agu_cost, positions_of_marks_absent_variables) 
{
    CHECK_VEC(agu::positions_of(4, {0, 2}), {0, -1, 1, -1});
}

// soa_cost()

TEST(agu_cost, soa_cost_charges_only_hops_beyond_R) 
{
    const EdgeList edges = {{0, 1, 5}, {0, 3, 2}};
    CHECK_EQ(agu::soa_cost(4, {0, 1, 2, 3}, edges, 1), 2);
    CHECK_EQ(agu::soa_cost(4, {0, 1, 2, 3}, edges, 3), 0);  // edges fit within R
}

TEST(agu_cost, soa_cost_reproduces_the_paper_order_of_first_use) 
{
    const vector<int> order_of_first_use = {a, b, c, g, f, e, d};
    CHECK_EQ(agu::soa_cost(JM_N, order_of_first_use, jm_edges(), 1), 6);  // J&M Fig. 1
}

TEST(agu_cost, soa_cost_ignores_edges_outside_the_layout) 
{
    // Edge (2,3) touches variables this layout does not contain, so it must
    // not be charged. Otherwise per-AR scoring under GOA double-counts.
    const EdgeList edges = {{0, 1, 5}, {2, 3, 9}};
    CHECK_EQ(agu::soa_cost(4, {0, 1}, edges, 1), 0);
}

TEST(agu_cost, soa_cost_handles_degenerate_input) 
{
    CHECK_EQ(agu::soa_cost(0, {}, {}, 1), 0);
    CHECK_EQ(agu::soa_cost(4, {}, {{0, 1, 5}}, 1), 0);
}

// reg_subsequence()

TEST(agu_cost, reg_subsequence_keeps_only_one_registers_accesses) 
{
    const vector<int> seq = {0, 1, 2, 0, 2};
    const vector<int> ar_of_var = {0, 1, 0};

    CHECK_VEC(agu::reg_subsequence(seq, ar_of_var, 0), {0, 2, 0, 2});
    CHECK_VEC(agu::reg_subsequence(seq, ar_of_var, 1), {1});
}

TEST(agu_cost, reg_subsequence_preserves_repeats_so_weights_survive) 
{
    // This is the reason a per-AR graph is rebuilt from the subsequence rather
    // than filtered from the full graph. Here 0 and 2 become adjacent three
    // times once var 1 is removed, though they are never adjacent in `seq`.
    const vector<int> seq = {0, 1, 2, 1, 0, 1, 2};
    const vector<int> ar_of_var = {0, 1, 0};

    const vector<int> sub = agu::reg_subsequence(seq, ar_of_var, 0);
    CHECK_VEC(sub, {0, 2, 0, 2});

    const EdgeList from_sub = mwpc::build_access_graph(3, sub);
    CHECK_EQ(from_sub.size(), (size_t)1);
    CHECK_EQ(std::get<2>(from_sub[0]), 3);  // weight 3 from the subsequence

    const EdgeList full = mwpc::build_access_graph(3, seq);
    for (const auto &[u, v, w] : full) CHECK(!(u == 0 && v == 2));  // 0 and 2 are never adjacent in the full sequence
}

// goa_cost()

TEST(agu_cost, goa_cost_sums_per_register_costs_plus_initial_loads) 
{
    const vector<int> seq       = {0, 1, 2, 3, 0, 1};
    const vector<int> ar_of_var = {0, 0, 1, 1};  // vars 0,1 -> AR0; vars 2,3 -> AR1
    const vector<vector<int>> layouts = {{0, 1}, {2, 3}};  // memory order per AR

    agu::Machine m;
    m.A = 2;
    m.R = 1;

    // Step through what goa_cost builds internally, so a failure here points
    // at exactly which AR's subgraph or layout is wrong.
    const EdgeList ar0_edges = mwpc::build_access_graph(4, agu::reg_subsequence(seq, ar_of_var, 0));
    const EdgeList ar1_edges = mwpc::build_access_graph(4, agu::reg_subsequence(seq, ar_of_var, 1));
    CHECK_EQ(agu::soa_cost(4, layouts[0], ar0_edges, m.R), 0);  // (0,1) adjacent, within R
    CHECK_EQ(agu::soa_cost(4, layouts[1], ar1_edges, m.R), 0);  // (2,3) adjacent, within R

    CHECK_EQ(agu::goa_cost(4, seq, ar_of_var, layouts, m), 2);  // 2 initial AR loads, no per-AR cost
}

TEST(agu_cost, goa_cost_with_one_register_matches_soa_plus_one_load) 
{
    agu::Machine m;
    m.A = 1;
    m.R = 1;

    const vector<int> ar_of_var(JM_N, 0);  // every variable on AR0
    const vector<int> layout = {a, b, c, g, f, e, d};

    const int soa = agu::soa_cost(JM_N, layout, jm_edges(), 1);
    CHECK_EQ(agu::goa_cost(JM_N, jm_sequence, ar_of_var, {layout}, m), soa + 1);
}

TEST(agu_cost, goa_cost_without_registers_is_zero) 
{
    agu::Machine m;
    m.A = 0;
    CHECK_EQ(agu::goa_cost(4, {0, 1}, {0, 0}, {}, m), 0);
}

// ── brute_force_optimal_soa ───────────────────────────────────────────────────

TEST(agu_cost, brute_force_finds_the_paper_optimum) 
{
    const agu::BruteForceResult r = agu::brute_force_optimal_soa(JM_N, jm_edges(), 1);

    CHECK(r.completed);
    CHECK_EQ(r.cost, 3);                  // paper: three fewer than the OFU layout's six
    CHECK_EQ(r.layouts_examined, 2520LL); // 7!/2 -- each mirrored pair scored once
    CHECK_EQ(r.layout.size(), (size_t)JM_N);

    // The reported layout must actually achieve the reported cost.
    CHECK_EQ(agu::soa_cost(JM_N, r.layout, jm_edges(), 1), r.cost);
}

TEST(agu_cost, brute_force_returns_a_layout_when_the_optimum_is_zero) 
{
    // Regression guard. BruteForceResult::cost defaults to 0, so a bare
    // `c < r.cost` comparison never fires on a zero-cost instance and the
    // layout silently comes back empty. Zero-cost instances are common: any
    // layout whose every edge fits inside R.
    const EdgeList edges = {{0, 1, 5}};
    const agu::BruteForceResult r = agu::brute_force_optimal_soa(3, edges, 1);

    CHECK(r.completed);
    CHECK_EQ(r.cost, 0);
    CHECK_EQ(r.layout.size(), (size_t)3);  // must not be empty
}

TEST(agu_cost, brute_force_refuses_instances_past_max_vars) 
{
    const agu::BruteForceResult r = agu::brute_force_optimal_soa(12, {{0, 1, 1}}, 1, 11);
    CHECK(!r.completed);
}

TEST(agu_cost, brute_force_handles_trivial_sizes) 
{
    const agu::BruteForceResult zero = agu::brute_force_optimal_soa(0, {}, 1);
    CHECK(zero.completed);

    // n <= 2 has exactly one layout up to mirroring.
    const agu::BruteForceResult two = agu::brute_force_optimal_soa(2, {{0, 1, 4}}, 1);
    CHECK(two.completed);
    CHECK_EQ(two.layouts_examined, 1LL);
    CHECK_EQ(two.cost, 0);  // adjacent slots, within R
}

TEST(agu_cost, brute_force_is_never_beaten_by_the_greedy_heuristic) 
{
    // Exhaustive search is optimal by construction, so the greedy path cover
    // can tie it but never beat it. Guards both implementations at once.
    const EdgeList edges = jm_edges();
    const agu::BruteForceResult r = agu::brute_force_optimal_soa(JM_N, edges, 1);
    const int greedy = agu::soa_cost(JM_N, mwpc::solve(JM_N, edges), edges, 1);

    CHECK(greedy >= r.cost);
}
