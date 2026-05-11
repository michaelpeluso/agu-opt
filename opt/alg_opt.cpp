// opt/alg_opt.cpp — Algebraic optimizer: Sethi-Ullman operand reordering
//
// Sethi & Ullman (1970) §2–3:
//   L1. Leaf left-child  → reg_need = 1
//       Leaf right-child → reg_need = 0  (fetched from storage at use time)
//   L2. Interior node with children (l, r):
//       l ≠ r → reg_need = max(l, r)
//       l = r → reg_need = l + 1
//
// After labeling, for every commutative node where the right subtree is
// heavier than the left, swap left/right so the heavier operand is evaluated
// first.  Re-label after each swap (Algorithm 2, §3).

#include "opt/alg_opt.h"
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

using std::string;
using std::unordered_map;
using std::vector;

namespace opt
{

    // ---------------------------------------------------------------------------
    // Helpers
    // ---------------------------------------------------------------------------

    static bool is_commutative(ir::Opcode op)
    {
        return op == ir::Opcode::ADD || op == ir::Opcode::MUL;
    }

    static bool is_binary(ir::Opcode op)
    {
        return op == ir::Opcode::ADD || op == ir::Opcode::SUB || op == ir::Opcode::MUL || op == ir::Opcode::SDIV;
    }

    // ---------------------------------------------------------------------------
    // Expression tree node
    // ---------------------------------------------------------------------------
    struct Node
    {
        bool is_leaf = true;
        bool comm = false;   // inner node: operator is commutative
        bool is_imm = false; // leaf node:  value is an immediate constant
        string var;          // leaf & !is_imm: SSA register name
        long long ival = 0;  // leaf &  is_imm: immediate value
        int instr_idx = -1;  // inner: index into bb.instrs
        int reg_need = 0;
        Node *left = nullptr;
        Node *right = nullptr;
    };

    // Algorithm 1 (§2): bottom-up labeling of the tree
    // Returns number of registers needed to evaluate this subtree
    static int su_label2(Node *n, bool is_left)
    {
        if (n->is_leaf)
        {
            n->reg_need = is_left ? 1 : 0; // core Sethi-Ullman rule
            return n->reg_need;
        }
        int l = su_label2(n->left, true);
        int r = su_label2(n->right, false);
        n->reg_need = (l == r) ? l + 1 : std::max(l, r); // handles tie
        return n->reg_need;
    }

    // Algorithm 2 (§3): bottom-up flip of commutative nodes
    // Returns number of flips performed
    static int flip_commutative(Node *n)
    {
        if (!n || n->is_leaf)
            return 0;
        int count = flip_commutative(n->left) + flip_commutative(n->right);
        if (n->comm && n->left && n->right &&
            n->right->reg_need > n->left->reg_need)
        {
            std::swap(n->left, n->right); // flip tree node
            ++count;
        }
        return count;
    }

    // ---------------------------------------------------------------------------
    // Tree builder
    // ---------------------------------------------------------------------------

    // Build a Node tree rooted at the instruction at instr_idx in bb.instrs.
    // Nodes are allocated from `arena` (a pre-reserved vector); no heap allocs.
    // Operands that are defined by single-use binary ops in the same block
    // (tracked in local_defs) become interior nodes; everything else is a leaf.
    static Node *build_tree(int instr_idx,
                            const ir::BasicBlock &bb,
                            const unordered_map<string, int> &local_defs,
                            unordered_map<int, Node *> &cache,
                            vector<Node> &arena)
    {
        auto it = cache.find(instr_idx);
        if (it != cache.end())
            return it->second;

        const ir::Instruction &ins = bb.instrs[instr_idx];

        arena.emplace_back();
        Node *root = &arena.back();
        root->is_leaf = false;
        root->comm = is_commutative(ins.op);
        root->instr_idx = instr_idx;
        cache[instr_idx] = root;

        for (int side = 0; side < 2; ++side)
        {
            const ir::Value &v = ins.srcs[side];
            Node *child = nullptr;
            if (!v.is_imm)
            {
                auto dit = local_defs.find(v.name);
                if (dit != local_defs.end())
                    child = build_tree(dit->second, bb, local_defs, cache, arena);
            }
            if (!child)
            {
                arena.emplace_back();
                child = &arena.back();
                child->is_leaf = true;
                child->is_imm = v.is_imm;
                child->ival = v.ival;
                if (!v.is_imm)
                    child->var = v.name;
            }
            if (side == 0)
                root->left = child;
            else
                root->right = child;
        }
        return root;
    }

    // ---------------------------------------------------------------------------
    // Main pass: one basic block
    // ---------------------------------------------------------------------------

    // Process one basic block.  Returns the number of operand swaps made.
    static int process_block(ir::BasicBlock &bb)
    {
        // Single pass over the block: build local_defs and use-counts together.
        // local_defs : binary-op dst name → instruction index
        // uses       : var name → number of times read in this block
        unordered_map<string, int> local_defs;
        unordered_map<string, int> uses;
        local_defs.reserve(bb.instrs.size());
        uses.reserve(bb.instrs.size() * 2); // most instrs have 1-2 srcs
        for (int i = 0; i < (int)bb.instrs.size(); ++i)
        {
            const auto &ins = bb.instrs[i];
            if (is_binary(ins.op) && !ins.dst.empty())
                local_defs[ins.dst] = i;
            for (const auto &v : ins.srcs)
                if (!v.is_imm)
                    uses[v.name]++;
            for (const auto &phi : ins.incoming)
                if (!phi.value.is_imm)
                    uses[phi.value.name]++;
        }

        // Filter binary defs to those with exactly one use (O(|local_defs|) ≤ O(N)).
        // Only single-use defs can be expanded into a sub-tree without turning
        // the tree into a DAG and invalidating Sethi-Ullman register labels.
        unordered_map<string, int> single_use_defs;
        single_use_defs.reserve(local_defs.size());
        for (auto &[name, idx] : local_defs)
            if (uses[name] == 1)
                single_use_defs[name] = idx;

        // Arena: all Node objects live here.  Reserve 2*N+4 upfront so that
        // emplace_back never reallocates (max tree size = 2*N-1 nodes).
        // arena.clear() between iterations resets length but keeps capacity.
        vector<Node> arena;
        arena.reserve(2 * bb.instrs.size() + 4);

        unordered_map<int, Node *> cache;
        int total_swaps = 0;

        for (int i = 0; i < (int)bb.instrs.size(); ++i)
        {
            auto &ins = bb.instrs[i];
            if (!is_binary(ins.op) || ins.srcs.size() < 2)
                continue;

            // Reset arena and cache for this tree.
            arena.clear();
            cache.clear();

            Node *root = build_tree(i, bb, single_use_defs, cache, arena);

            // Phase 1: label bottom-up.
            su_label2(root, /*is_left=*/true);

            // Phase 2: flip commutative nodes (Algorithm 2).
            int flips = flip_commutative(root);

            if (flips > 0)
            {
                // Phase 3: re-label after flips.
                su_label2(root, true);

                // Phase 4: write back operand order.
                // Walk every interior node and update its srcs[0/1].
                vector<Node *> stack = {root};
                while (!stack.empty())
                {
                    Node *n = stack.back();
                    stack.pop_back();
                    if (n->is_leaf)
                        continue;

                    auto &target = bb.instrs[n->instr_idx];
                    if (target.srcs.size() >= 2)
                    {
                        auto child_val = [&](Node *c) -> ir::Value
                        {
                            if (c->is_leaf)
                                return c->is_imm ? ir::Value::imm(c->ival)
                                                 : ir::Value::reg(c->var);
                            return ir::Value::reg(bb.instrs[c->instr_idx].dst);
                        };
                        target.srcs[0] = child_val(n->left);
                        target.srcs[1] = child_val(n->right);
                    }
                    if (n->left)
                        stack.push_back(n->left);
                    if (n->right)
                        stack.push_back(n->right);
                }
                total_swaps += flips;
            }
            // Free: arena.clear() at the top of the next iteration.
        }

        return total_swaps;
    }

    // ---------------------------------------------------------------------------
    // Public API
    // ---------------------------------------------------------------------------

    int alg_opt(ir::Module &mod)
    {
        int total = 0;
        for (auto &fn : mod.functions)
        {
            for (auto &bb : fn.blocks)
            {
                total += process_block(bb);
            }
        }
        return total;
    }

} // namespace opt
