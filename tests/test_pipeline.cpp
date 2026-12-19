// tests/test_pipeline.cpp
// End-to-end runs of pipeline::run on small programs with known answers.

#include "test_harness.h"
#include "ir/read_three_address.h"
#include "pipeline/driver.h"

using std::vector;

namespace {

vector<string> names(const vector<int> &ids, const vector<string> &vars)
{
    vector<string> out;
    for (int v : ids) out.push_back(vars[v]);
    return out;
}

} // namespace

TEST(pipeline, junger_mallach_fig1_end_to_end)
{
    // c = a + b;  f = g - c;  c = c - e;  d = c * f;
    const ir::Function f = ir::read_three_address("add, c, a, b,\nsub, f, g, c,\nsub, c, c, e,\nmult, d, c, f,\n");
    const pipeline::Report r = pipeline::run(f, pipeline::Options{});

    // One block; the access sequence is the paper's a b c g c f c e c c f d.
    CHECK_EQ(r.sequences.size(), (size_t)1);
    CHECK(names(r.sequences[0], r.memory_vars) ==
          (vector<string>{"a", "b", "c", "g", "c", "f", "c", "e", "c", "c", "f", "d"}));

    CHECK_EQ(r.first_use_cost, 6);  // J&M Fig. 1: order of first use costs 6
    CHECK_EQ(r.greedy_cost, 3);
    CHECK_EQ(r.optimal_cost, 3);
    CHECK(names(r.greedy, r.memory_vars) == (vector<string>{"a", "b", "g", "c", "f", "d", "e"}));  // the paper's own optimized layout
}

TEST(pipeline, register_allocation_keeps_colored_webs_out_of_memory)
{
    // Three webs, all simultaneously live, two registers: exactly one spills
    // and only that variable reaches offset assignment.
    const ir::Function f = ir::read_three_address(
        "assign, a, 1,\nassign, b, 2,\nassign, c, 3,\nadd, d, a, b,\nadd, d, d, c,\nreturn, , ,\n");

    pipeline::Options opt;
    opt.G = 2;
    const pipeline::Report r = pipeline::run(f, opt);

    int spilled = 0;
    for (int c : r.color) spilled += (c < 0);
    CHECK_EQ(spilled, 1);
    CHECK_EQ(r.memory_vars.size(), (size_t)1);
}

TEST(pipeline, separate_blocks_contribute_no_cross_block_edge)
{
    // Block 1 ends with an access to a and block 2 starts with c. They are
    // adjacent only across the boundary, so the graph must not join them.
    const ir::Function f = ir::read_three_address(
        "assign, b, a,\nbrgt, a, 0, L,\nL:\nassign, d, c,\nreturn, , ,\n");
    const pipeline::Report r = pipeline::run(f, pipeline::Options{});

    for (const auto &[u, v, w] : r.access_graph)
    {
        const string x = r.memory_vars[u], y = r.memory_vars[v];
        CHECK(!((x == "a" && y == "c") || (x == "c" && y == "a")));
    }
}

TEST(pipeline, coalescing_merges_a_copy_whose_webs_do_not_interfere)
{
    // a is dead once b = a copies it, so a1 and b1 never live together and
    // one register can hold both. The copy then needs no instruction.
    const ir::Function f = ir::read_three_address("assign, a, 1,\nassign, b, a,\nadd, c, b, b,\nreturn, , ,\n");

    pipeline::Options opt;
    opt.G = 1;
    const pipeline::Report r = pipeline::run(f, opt);

    CHECK(r.copies == (vector<std::pair<int, int>>{{1, 0}}));  // b1 <- a1
    CHECK_EQ(r.merged, 1);
    CHECK_EQ(r.color[0], 0);
    CHECK_EQ(r.color[1], 0);

    opt.coalesce = false;
    CHECK_EQ(pipeline::run(f, opt).merged, 0);
}

TEST(pipeline, coalescing_keeps_a_copy_whose_webs_interfere)
{
    // a is read again after b = a, so a1 and b1 are live together.
    const ir::Function f = ir::read_three_address("assign, a, 1,\nassign, b, a,\nadd, c, a, b,\nreturn, , ,\n");

    pipeline::Options opt;
    opt.G = 2;
    const pipeline::Report r = pipeline::run(f, opt);

    CHECK_EQ(r.copies.size(), (size_t)1);
    CHECK_EQ(r.merged, 0);
    CHECK(r.color[0] != r.color[1]);
}
