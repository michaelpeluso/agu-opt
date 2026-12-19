// tests/test_sethi_ullman.cpp
// Correctness cases for Sethi-Ullman labeling and commutative flipping
// (src/algorithms/sethi_ullman.h -- Sethi & Ullman 1970).
//
// Labeling rule under test:
//   leaf   : 1 when it is a left child, 0 when it is a right child
//   inner  : max(l, r), or l + 1 when l == r
// The label of the root is the number of registers needed to evaluate the
// tree without spilling.

#include "test_harness.h"
#include "algorithms/sethi_ullman.h"

namespace {

// Build `x op y` over two leaves. Returns the root's arena index.
int make_binary(std::vector<su::Node> &arena, bool commutative) 
{
    const int left  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int right = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int root  = (int)arena.size();
    arena.push_back(su::make_inner(0, commutative, left, right));
    return root;
}

} // namespace

// ── su_label ──────────────────────────────────────────────────────────────────

TEST(sethi_ullman, single_leaf_labels_by_side) 
{
    // A leaf needs one register when evaluated as a left operand, none as a
    // right operand (it can be an addressing-mode operand of the parent).
    std::vector<su::Node> arena = {su::make_leaf_reg(0)};
    CHECK_EQ(su::su_label(0, true, arena), 1);
    CHECK_EQ(su::su_label(0, false, arena), 0);
}

TEST(sethi_ullman, simple_binary_needs_one_register) 
{
    // (a + b): left leaf -> 1, right leaf -> 0, root -> max(1, 0) = 1.
    std::vector<su::Node> arena;
    const int root = make_binary(arena, true);

    CHECK_EQ(su::su_label(root, true, arena), 1);
    CHECK_EQ(su::nd_reg(arena[root]), 1);
}

TEST(sethi_ullman, balanced_tree_needs_two_registers) 
{
    // ((a + b) + (c + d)): both subtrees label 1, and equal labels force
    // l + 1 = 2. This is the classic Sethi-Ullman result -- a balanced tree
    // of depth 2 cannot be evaluated in one register.
    std::vector<su::Node> arena;

    const int a  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b  = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int ab = (int)arena.size(); arena.push_back(su::make_inner(0, true, a, b));

    const int cc = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int dd = (int)arena.size(); arena.push_back(su::make_leaf_reg(3));
    const int cd = (int)arena.size(); arena.push_back(su::make_inner(1, true, cc, dd));

    const int root = (int)arena.size();
    arena.push_back(su::make_inner(2, true, ab, cd));

    CHECK_EQ(su::su_label(root, true, arena), 2);
    CHECK_EQ(su::nd_reg(arena[ab]), 1);
    CHECK_EQ(su::nd_reg(arena[cd]), 1);
}

TEST(sethi_ullman, left_leaning_chain_stays_at_one_register) 
{
    // ((a + b) + c) + d -- every right operand is a bare leaf, labelled 0, so
    // no node ever ties and the whole chain evaluates in one register.
    // Contrast with the balanced tree above: same node count, twice the
    // register pressure. Shape, not size, is what drives the label.
    std::vector<su::Node> arena;

    const int a  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b  = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int ab = (int)arena.size(); arena.push_back(su::make_inner(0, true, a, b));

    const int c   = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int abc = (int)arena.size(); arena.push_back(su::make_inner(1, true, ab, c));

    const int d = (int)arena.size(); arena.push_back(su::make_leaf_reg(3));
    const int root = (int)arena.size();
    arena.push_back(su::make_inner(2, true, abc, d));

    CHECK_EQ(su::su_label(root, true, arena), 1);
}

TEST(sethi_ullman, right_leaning_chain_ties_and_costs_two) 
{
    // (a + (b + (c + d))) -- the mirror image. At the middle node the left
    // leaf labels 1 and the right subtree also labels 1, and equal labels
    // force l + 1. Included because the naive intuition "chains are cheap"
    // is wrong: it is left-leaning chains that are cheap.
    std::vector<su::Node> arena;

    const int d  = (int)arena.size(); arena.push_back(su::make_leaf_reg(3));
    const int c  = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int cd = (int)arena.size(); arena.push_back(su::make_inner(0, true, c, d));

    const int b   = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int bcd = (int)arena.size(); arena.push_back(su::make_inner(1, true, b, cd));

    const int a = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int root = (int)arena.size();
    arena.push_back(su::make_inner(2, true, a, bcd));

    CHECK_EQ(su::su_label(root, true, arena), 2);
    CHECK_EQ(su::nd_reg(arena[bcd]), 2);  // the tie happens here
}

// ── flip_commutative ──────────────────────────────────────────────────────────

TEST(sethi_ullman, flip_moves_the_heavier_subtree_left) 
{
    // root = leaf + ((a + b) + (c + d)). The balanced right subtree labels 2
    // against the left leaf's 1, so a commutative root must swap to evaluate
    // the heavier side first.
    std::vector<su::Node> arena;

    const int a  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b  = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int ab = (int)arena.size(); arena.push_back(su::make_inner(0, true, a, b));

    const int c  = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int d  = (int)arena.size(); arena.push_back(su::make_leaf_reg(3));
    const int cd = (int)arena.size(); arena.push_back(su::make_inner(1, true, c, d));

    const int bal = (int)arena.size(); arena.push_back(su::make_inner(2, true, ab, cd));

    const int leaf = (int)arena.size(); arena.push_back(su::make_leaf_reg(4));
    const int root = (int)arena.size();
    arena.push_back(su::make_inner(3, true, leaf, bal));

    su::su_label(root, true, arena);
    CHECK_EQ(su::nd_reg(arena[bal]), 2);   // heavier
    CHECK_EQ(su::nd_reg(arena[leaf]), 1);  // lighter

    const int swaps = su::flip_commutative(root, arena);

    CHECK_EQ(swaps, 1);
    CHECK_EQ(su::nd_left(arena[root]), bal);    // heavier subtree now on the left
    CHECK_EQ(su::nd_right(arena[root]), leaf);
}

TEST(sethi_ullman, flip_moves_a_lone_left_leaf_right_on_a_tie) 
{
    // root = leaf + (a + b). Both sides label 1, so the root needs 2. On the
    // right the leaf labels 0 and the root needs 1 (the paper's Algorithm 2).
    std::vector<su::Node> arena;

    const int a  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b  = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int ab = (int)arena.size(); arena.push_back(su::make_inner(0, true, a, b));

    const int leaf = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int root = (int)arena.size();
    arena.push_back(su::make_inner(1, true, leaf, ab));

    su::su_label(root, true, arena);
    CHECK_EQ(su::nd_reg(arena[ab]), su::nd_reg(arena[leaf]));  // tied
    CHECK_EQ(su::nd_reg(arena[root]), 2);

    CHECK_EQ(su::flip_commutative(root, arena), 1);
    CHECK_EQ(su::su_label(root, true, arena), 1);  // one register saved
}

TEST(sethi_ullman, flip_leaves_two_leaves_alone) 
{
    // (a + b): swapping two leaves cannot lower the label.
    std::vector<su::Node> arena;
    const int root = make_binary(arena, true);

    su::su_label(root, true, arena);
    CHECK_EQ(su::flip_commutative(root, arena), 0);
}

TEST(sethi_ullman, flip_leaves_non_commutative_nodes_alone) 
{
    // Same shape, but the root is a subtraction: swapping would change the
    // result, so the label advantage must be forfeited.
    std::vector<su::Node> arena;

    const int a  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b  = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int ab = (int)arena.size(); arena.push_back(su::make_inner(0, true, a, b));

    const int leaf = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int root = (int)arena.size();
    arena.push_back(su::make_inner(1, false, leaf, ab));  // not commutative

    su::su_label(root, true, arena);
    const int swaps = su::flip_commutative(root, arena);

    CHECK_EQ(swaps, 0);
    CHECK_EQ(su::nd_left(arena[root]), leaf);  // unchanged
}

TEST(sethi_ullman, flip_is_a_no_op_when_already_ordered) 
{
    // Heavier subtree already on the left: nothing to do.
    std::vector<su::Node> arena;

    const int a  = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b  = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int ab = (int)arena.size(); arena.push_back(su::make_inner(0, true, a, b));

    const int leaf = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int root = (int)arena.size();
    arena.push_back(su::make_inner(1, true, ab, leaf));

    su::su_label(root, true, arena);
    CHECK_EQ(su::flip_commutative(root, arena), 0);
}

TEST(sethi_ullman, flip_on_a_leaf_does_nothing) 
{
    std::vector<su::Node> arena = {su::make_leaf_reg(0)};
    CHECK_EQ(su::flip_commutative(0, arena), 0);
}

TEST(sethi_ullman, walkthrough_tree_drops_from_two_registers_to_one)
{
    // b = u * p with p = b + a, from examples/walkthrough.ir. p is used once,
    // so it folds into the tree. The leaf u on the left ties the add's label,
    // forcing a second register until the flip moves u to the right.
    std::vector<su::Node> arena;

    const int u   = (int)arena.size(); arena.push_back(su::make_leaf_reg(0));
    const int b   = (int)arena.size(); arena.push_back(su::make_leaf_reg(1));
    const int a   = (int)arena.size(); arena.push_back(su::make_leaf_reg(2));
    const int add = (int)arena.size(); arena.push_back(su::make_inner(0, true, b, a));
    const int mul = (int)arena.size(); arena.push_back(su::make_inner(1, true, u, add));

    CHECK_EQ(su::su_label(mul, true, arena), 2);
    CHECK_EQ(su::flip_commutative(mul, arena), 1);
    CHECK_EQ(su::nd_left(arena[mul]), add);  // the add now evaluates first
    CHECK_EQ(su::su_label(mul, true, arena), 1);
}
