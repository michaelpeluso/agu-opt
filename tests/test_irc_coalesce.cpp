// tests/test_irc_coalesce.cpp
// Correctness cases for conservative coalescing

#include "test_harness.h"
#include "algorithms/irc_coalesce.h"

// Briggs' test
TEST(irc_coalesce, briggs_allows_merging_low_degree_neighbourhoods) 
{
    // 0-2 and 1-2: merging 0 and 1 yields a node whose only neighbour is 2,
    // and 2's degree is below k, so nothing high-degree results.
    irc::InterferenceGraph g(4);
    g.add_edge(0, 2);
    g.add_edge(1, 2);

    CHECK(irc::briggs_test(g, 0, 1, 4));
}

TEST(irc_coalesce, briggs_refuses_when_too_many_neighbours_stay_high_degree) 
{
    // 0 and 1 each touch three nodes that already have degree 3. With k = 2
    // the merged neighbourhood keeps at least k high-degree members, so the
    // merge is not provably safe.
    irc::InterferenceGraph g(8);
    for (uint16_t n = 2; n < 5; ++n) 
    {
        g.add_edge(0, n);
        g.add_edge(1, n);
        g.add_edge(n, 5);
    }

    CHECK(!irc::briggs_test(g, 0, 1, 2));
}

// George's test
TEST(irc_coalesce, george_allows_merge_when_neighbours_already_interfere) 
{
    // t = 0 has one neighbour, 2, and s = 1 already interferes with 2, so
    // merging 0 into 1 adds no new interference for any high-degree node.
    irc::InterferenceGraph g(4);
    g.add_edge(0, 2);
    g.add_edge(1, 2);

    CHECK(irc::george_test(g, 0, 1, 2));
}

TEST(irc_coalesce, george_refuses_when_a_high_degree_neighbour_is_unshared) 
{
    // t = 0 touches high-degree node 2, but s = 1 does not, so merging would
    // hand 2 a neighbour it did not have.
    irc::InterferenceGraph g(8);
    g.add_edge(0, 2);
    g.add_edge(2, 3);
    g.add_edge(2, 4);
    g.add_edge(2, 5);

    CHECK(!irc::george_test(g, 0, 1, 2));
}

TEST(irc_coalesce, george_is_asymmetric) 
{
    // The test merges t into s and is not symmetric in its arguments, which is
    // why callers try both directions before giving up.
    irc::InterferenceGraph g(8);
    g.add_edge(0, 2);   // t = 0: single low-degree neighbour
    g.add_edge(1, 3);   // s = 1: neighbour 3 is high degree
    g.add_edge(3, 4);
    g.add_edge(3, 5);
    g.add_edge(3, 6);

    const bool zero_into_one = irc::george_test(g, 0, 1, 2);
    const bool one_into_zero = irc::george_test(g, 1, 0, 2);
    CHECK(zero_into_one != one_into_zero);
}

// coalesce_pairs
TEST(irc_coalesce, coalesce_pairs_merges_a_safe_copy) 
{
    // A copy between 0 and 1, which do not interfere and whose neighbourhoods
    // are trivial. The pair must merge and land in one union-find class.
    irc::InterferenceGraph g(4);
    g.add_edge(0, 2);
    g.add_edge(1, 2);

    irc::UF uf(4);
    const int merged = irc::coalesce_pairs(g, uf, {{0, 1}}, 4);

    CHECK_EQ(merged, 1);
    CHECK_EQ((int)uf.find(0), (int)uf.find(1));
}

TEST(irc_coalesce, coalesce_pairs_never_merges_interfering_nodes) 
{
    // 0 and 1 are simultaneously live. Merging them would put two live values
    // in one register -- always wrong, regardless of what the tests say.
    irc::InterferenceGraph g(4);
    g.add_edge(0, 1);

    irc::UF uf(4);
    const int merged = irc::coalesce_pairs(g, uf, {{0, 1}}, 4);

    CHECK_EQ(merged, 0);
    CHECK(uf.find(0) != uf.find(1));
}

TEST(irc_coalesce, coalesce_pairs_reports_zero_for_no_copies) 
{
    irc::InterferenceGraph g(4);
    g.add_edge(0, 1);

    irc::UF uf(4);
    CHECK_EQ(irc::coalesce_pairs(g, uf, {}, 4), 0);
}

// Union-find
TEST(irc_coalesce, union_find_merges_transitively) 
{
    irc::UF uf(5);

    CHECK(uf.unite(0, 1));
    CHECK(uf.unite(1, 2));
    CHECK(!uf.unite(0, 2));  // already one class

    CHECK_EQ((int)uf.find(0), (int)uf.find(2));
    CHECK(uf.find(0) != uf.find(3));
}
