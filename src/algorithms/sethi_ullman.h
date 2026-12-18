// src/algorithms/sethi_ullman.h
//
// ABSTRACT
//   Labels an expression tree with the minimum register count needed to
//   evaluate it, then reorders commutative operands so the heavier subtree
//   is evaluated first -- the classical result that shape, not size, drives
//   register pressure.
//
//   Algorithm (three phases):
//   LABEL   Bottom-up: leaf-as-left-child = 1, leaf-as-right-child = 0,
//           interior = max(l, r), or l + 1 when l == r.
//   FLIP    For every commutative node where right_label > left_label, or
//           where only the left child is a leaf, swap the children.
//   Re-label after flips to read the reduced register count.
//
//   The arena is a flat vector<Node> (Node = uint64_t). Callers build it
//   with make_inner / make_leaf_reg / make_leaf_imm, then call su_label()
//   and flip_commutative(). The "payload" field in leaf nodes is entirely
//   caller-defined -- this header never interprets it.
//
//   Bit layout:
//     0       is_leaf
//     1       flag  (inner: commutative; leaf: is_imm)
//     7:2     reg_need  (Sethi-Ullman label, 0-63)
//     19:8    left_idx  (inner only)
//     31:20   right_idx (inner only)
//     41:32   instr_idx (inner only -- caller's instruction index)
//     63:42   payload   (leaf only -- caller-defined index)
//
//   References:
//   Sethi & Ullman, "The Generation of Optimal Code for Arithmetic Expressions"

#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

namespace su {

// Arena/instr-index size limits implied by the bit layout above (12-bit
// left/right, 10-bit instr_idx) -- build_tree() stops descending past these
// so a pathological single-owner chain cannot overflow the bitfields.
constexpr std::size_t kMaxInnerNodes = 1000;
constexpr std::size_t kMaxArenaNodes = 4000;

using Node = uint64_t;

// ── Bit positions ────────────────────────────────────────────────────────────

static constexpr int ND_FLAG_SH    = 1;
static constexpr int ND_REG_SH     = 2;
static constexpr int ND_LEFT_SH    = 8;
static constexpr int ND_RIGHT_SH   = 20;
static constexpr int ND_INSTR_SH   = 32;
static constexpr int ND_PAYLOAD_SH = 42;

// ── Accessors ────────────────────────────────────────────────────────────────

inline bool nd_is_leaf (Node n) { return (n & 0x1ull) != 0; }
inline bool nd_flag    (Node n) { return ((n >> ND_FLAG_SH)    & 0x1ull)   != 0; }
inline int  nd_reg     (Node n) { return (int)((n >> ND_REG_SH)    & 0x3Full);  }
inline int  nd_left    (Node n) { return (int)((n >> ND_LEFT_SH)   & 0xFFFull); }
inline int  nd_right   (Node n) { return (int)((n >> ND_RIGHT_SH)  & 0xFFFull); }
inline int  nd_instr   (Node n) { return (int)((n >> ND_INSTR_SH)  & 0x3FFull); }
inline int  nd_payload (Node n) { return (int)((n >> ND_PAYLOAD_SH)& 0x3FFFFFull); }

inline Node nd_set_reg  (Node n, int v) { return (n & ~(0x3Full   << ND_REG_SH))   | ((uint64_t)(v & 0x3F)     << ND_REG_SH);   }
inline Node nd_set_left (Node n, int v) { return (n & ~(0xFFFull  << ND_LEFT_SH))  | ((uint64_t)(v & 0xFFF)    << ND_LEFT_SH);  }
inline Node nd_set_right(Node n, int v) { return (n & ~(0xFFFull  << ND_RIGHT_SH)) | ((uint64_t)(v & 0xFFF)    << ND_RIGHT_SH); }

// ── Constructors ─────────────────────────────────────────────────────────────

inline Node make_inner(int instr, bool comm, int li, int ri)
{
    return ((uint64_t)(comm ? 1u : 0u)          << ND_FLAG_SH)  |
           ((uint64_t)(unsigned(instr) & 0x3FFu) << ND_INSTR_SH) |
           ((uint64_t)(unsigned(li)    & 0xFFFu) << ND_LEFT_SH)  |
           ((uint64_t)(unsigned(ri)    & 0xFFFu) << ND_RIGHT_SH);
}

// Leaf where payload indexes into the caller's vars[] array (non-constant value).
inline Node make_leaf_reg(int payload)
{
    return 0x1ull | ((uint64_t)(unsigned(payload) & 0x3FFFFFu) << ND_PAYLOAD_SH);
}

// Leaf where payload indexes into the caller's imms[] array (constant value).
inline Node make_leaf_imm(int payload)
{
    return 0x3ull | ((uint64_t)(unsigned(payload) & 0x3FFFFFu) << ND_PAYLOAD_SH);
}

// ── Core algorithm ────────────────────────────────────────────────────────────

// LABEL: assign Sethi-Ullman register-need labels bottom-up.
//
// root_idx : arena index of the node to label
// is_left  : true for the outermost call and any left child; false for a
//            right child -- a bare right-leaf needs zero registers since it
//            can be an addressing-mode operand of its parent
// arena    : node storage, written in place
// returns  : the label assigned to arena[root_idx]
//
// in  : (a + b), i.e. a commutative inner node over two leaves, is_left = true
// out : 1
//      left leaf labels 1 (it's a left child), right leaf labels 0,
//      root = max(1, 0) = 1
int su_label(int root_idx, bool is_left, std::vector<Node> &arena);

// FLIP: reorder children of commutative nodes so the heavier subtree is on
// the left (evaluated first -> lower peak register pressure). Requires
// su_label() to have already run, since it reads the labels it swaps by.
//
// root_idx : arena index of the subtree root
// arena    : node storage, written in place
// returns  : the number of child-pair swaps made
//
// in  : leaf + ((a+b) + (c+d))  -- root's left leaf labels 1, right subtree
//      labels 2, already su_label()'d
// out : 1
//      root's left/right indices are swapped so the heavier (label 2)
//      subtree evaluates first
//
// A tie swaps only when the left child is a leaf and the right is not: the
// leaf's label drops from 1 to 0 on the right (Sethi & Ullman, Algorithm 2).
// Labels are stale after a swap, so re-run su_label() to read the new count.
int flip_commutative(int root_idx, std::vector<Node> &arena);

// ── Generic tree-builder ─────────────────────────────────────────────────────
//
// Turns a caller's expression DAG (rooted at `root`, of the caller's own
// value type V -- e.g. an LLVM Value*) into a su::Node arena, descending
// into "single-owner" binary-operator children only: a value used more
// than once is a tree boundary (its own computation belongs to whichever
// consumer's tree needs it, not necessarily this one) and becomes a leaf
// instead of being folded in. Memoized per call so a value reachable two
// ways within one root's subtree gets a single node.
//
// Fully IR-agnostic -- no concrete IR type appears in this header. Callers
// supply small accessor callbacks for their own IR; a unit test can supply
// the same callbacks over a plain hand-built DAG of ints or structs.
//
// root         : the DAG node to build from
// arena        : node storage, appended to
// instrs       : parallel array of the caller's V values for each inner node
// leaves       : parallel array of the caller's V values for each leaf
// memo         : root -> arena index, so a shared value is not rebuilt
// is_binary, is_commutative, is_single_owner, is_constant : predicates on V
// left_of, right_of : child accessors on V
// returns      : the arena index of the root node
template <typename V>
int build_tree(V root, std::vector<Node> &arena,
               std::vector<V> &instrs, std::vector<V> &leaves,
               std::unordered_map<V, int> &memo,
               const std::function<bool(V)> &is_binary,
               const std::function<bool(V)> &is_commutative,
               const std::function<bool(V)> &is_single_owner,
               const std::function<bool(V)> &is_constant,
               const std::function<V(V)>    &left_of,
               const std::function<V(V)>    &right_of)
{
    auto it = memo.find(root);
    if (it != memo.end()) return it->second;

    bool canDescend = is_binary(root) && is_single_owner(root) &&
                      instrs.size() < kMaxInnerNodes &&
                      arena.size() + 2 < kMaxArenaNodes;

    int idx = (int)arena.size();
    if (canDescend)
    {
        int li = build_tree(left_of(root), arena, instrs, leaves, memo,
                            is_binary, is_commutative, is_single_owner,
                            is_constant, left_of, right_of);
        int ri = build_tree(right_of(root), arena, instrs, leaves, memo,
                            is_binary, is_commutative, is_single_owner,
                            is_constant, left_of, right_of);
        int instr_idx = (int)instrs.size();
        instrs.push_back(root);
        arena.push_back(make_inner(instr_idx, is_commutative(root), li, ri));
    }
    else
    {
        int payload = (int)leaves.size();
        leaves.push_back(root);
        arena.push_back(is_constant(root) ? make_leaf_imm(payload)
                                          : make_leaf_reg(payload));
    }
    memo[root] = idx;
    return idx;
}

} // namespace su
