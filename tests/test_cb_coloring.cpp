// tests/test_cb_coloring.cpp
// Correctness cases for Chaitin-Briggs optimistic coloring
// (src/algorithms/cb_coloring.h -- Briggs, Cooper & Torczon 1994).
//
// The headline case is the diamond graph from Briggs et al. Sec. 2: a 4-cycle
// with k = 2. Every node has degree 2, so Chaitin's original algorithm finds
// no node to simplify and spills one. The graph is nonetheless 2-colorable
// (a 4-cycle is bipartite), and optimistic coloring finds that colouring by
// pushing a spill candidate and discovering at select time that a colour is
// still free. Reproducing "no spills" here is the paper's whole claim.

#include "test_harness.h"
#include "algorithms/cb_coloring.h"

#include <algorithm>

namespace {

// Greedy first-free colour assignment, standing in for the register-class
// aware tryColor the real allocator supplies.
struct Colorer {
    std::vector<cb::IGNode> &nodes;
    std::vector<int>         color;
    int                      k;
    int                      spills = 0;

    Colorer(std::vector<cb::IGNode> &n, int k_) 
        : nodes(n), color(n.size(), -1), k(k_) {}

    bool try_color(unsigned idx) 
    {
        std::vector<bool> taken(k, false);
        for (unsigned nb : nodes[idx].adj) 
        {
            if (color[nb] >= 0) taken[color[nb]] = true;
        }

        for (int c = 0; c < k; ++c) 
        {
            if (!taken[c]) { color[idx] = c; return true; }
        }
        return false;
    }

    // Every edge must join differently-coloured nodes.
    bool coloring_is_valid() const 
    {
        for (const cb::IGNode &n : nodes) 
        {
            if (color[n.id] < 0) continue;
            for (unsigned nb : n.adj) 
            {
                if (color[nb] >= 0 && color[nb] == color[n.id]) return false;
            }
        }
        return true;
    }
};

// Run simplify + select over `nodes` with a uniform k.
Colorer run_allocator(std::vector<cb::IGNode> &nodes, int k) 
{
    Colorer col(nodes, k);
    std::stack<unsigned> stk;

    cb::simplify_and_push(nodes, stk, [k](unsigned) { return (unsigned)k; });
    col.spills = cb::select_and_assign(
        nodes, stk,
        [&col](unsigned i) { return col.try_color(i); },
        [](unsigned)       { /* stack slot assignment is the caller's job */ });

    return col;
}

} // namespace

// ── build_interference_graph ─────────────────────────────────────────────────

TEST(cb_coloring, interference_graph_is_symmetric_with_correct_degrees) 
{
    // Triangle over {0,1,2}, node 3 isolated.
    const auto interferes = [](int i, int j) 
    {
        return (i < 3 && j < 3);
    };

    std::vector<cb::IGNode> nodes = cb::build_interference_graph(4, interferes);

    CHECK_EQ(nodes.size(), (size_t)4);
    CHECK_EQ(nodes[0].degree, 2);
    CHECK_EQ(nodes[1].degree, 2);
    CHECK_EQ(nodes[2].degree, 2);
    CHECK_EQ(nodes[3].degree, 0);

    // Adjacency must record both directions.
    CHECK(nodes[0].adj.count(1) == 1);
    CHECK(nodes[1].adj.count(0) == 1);
}

// ── The Briggs diamond ────────────────────────────────────────────────────────

TEST(cb_coloring, briggs_diamond_colors_without_spilling) 
{
    // 4-cycle 0-1, 1-3, 3-2, 2-0. Every degree is 2 and k is 2, so no node
    // simplifies; Chaitin would spill. Briggs' optimistic push must recover a
    // full 2-colouring instead.
    const auto interferes = [](int i, int j) 
    {
        const bool e01 = (i == 0 && j == 1) || (i == 1 && j == 0);
        const bool e13 = (i == 1 && j == 3) || (i == 3 && j == 1);
        const bool e32 = (i == 3 && j == 2) || (i == 2 && j == 3);
        const bool e20 = (i == 2 && j == 0) || (i == 0 && j == 2);
        return e01 || e13 || e32 || e20;
    };

    std::vector<cb::IGNode> nodes = cb::build_interference_graph(4, interferes);
    for (const cb::IGNode &n : nodes) CHECK_EQ(n.degree, 2);  // nothing to simplify

    Colorer col = run_allocator(nodes, 2);

    CHECK_EQ(col.spills, 0);          // the paper's claim
    CHECK(col.coloring_is_valid());
    for (int c : col.color) CHECK(c >= 0);
}

// ── Cases that must still spill ───────────────────────────────────────────────

TEST(cb_coloring, triangle_spills_when_only_two_colors_exist) 
{
    // K3 needs three colours; with k = 2 exactly one node must spill.
    // Optimism is not magic -- this guards against a colouring that "succeeds"
    // by handing neighbours the same register.
    const auto interferes = [](int i, int j) { return i != j; };

    std::vector<cb::IGNode> nodes = cb::build_interference_graph(3, interferes);
    Colorer col = run_allocator(nodes, 2);

    CHECK_EQ(col.spills, 1);
    CHECK(col.coloring_is_valid());  // whatever did get coloured is still legal
}

TEST(cb_coloring, independent_nodes_all_color) 
{
    const auto interferes = [](int, int) { return false; };

    std::vector<cb::IGNode> nodes = cb::build_interference_graph(5, interferes);
    Colorer col = run_allocator(nodes, 1);  // one register suffices

    CHECK_EQ(col.spills, 0);
    for (int c : col.color) CHECK_EQ(c, 0);
}

TEST(cb_coloring, complete_graph_colors_with_exactly_n_registers) 
{
    // K4 with k = 4: every node gets a distinct colour, no spills.
    const auto interferes = [](int i, int j) { return i != j; };

    std::vector<cb::IGNode> nodes = cb::build_interference_graph(4, interferes);
    Colorer col = run_allocator(nodes, 4);

    CHECK_EQ(col.spills, 0);
    CHECK(col.coloring_is_valid());

    std::vector<int> sorted = col.color;
    std::sort(sorted.begin(), sorted.end());
    CHECK_VEC(sorted, {0, 1, 2, 3});
}

TEST(cb_coloring, empty_graph_is_handled) 
{
    std::vector<cb::IGNode> nodes;
    Colorer col = run_allocator(nodes, 2);
    CHECK_EQ(col.spills, 0);
}
