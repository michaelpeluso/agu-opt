#pragma once
// opt/algorithms/sethi_ullman.h — Sethi-Ullman (1970) expression tree labeling
// and operand reordering.  Pure C++17; no LLVM or custom IR dependencies.
//
// Algorithm (three phases):
//   LABEL   Bottom-up: assign register-need labels.
//             leaf-left = 1, leaf-right = 0
//             interior  = max(l,r)  or  l+1  when l == r
//   FLIP    For every commutative node where right_label > left_label,
//           swap children so the heavier subtree is evaluated first.
//   (Optional) Re-label after flips.
//
// The arena is a flat vector<Node> (Node = uint64_t).  Callers build
// the arena with make_inner / make_leaf_reg / make_leaf_imm and then
// call su_label() + flip_commutative().  The semantics of the "payload"
// fields in leaf nodes are entirely up to the caller — this header does
// not interpret them.
//
// Bit layout:
//   0       is_leaf
//   1       flag  (inner: commutative;  leaf: is_imm)
//   7:2     reg_need  (Sethi-Ullman label, 0–63)
//   19:8    left_idx  (inner only)
//   31:20   right_idx (inner only)
//   41:32   instr_idx (inner only — caller's instruction index)
//   63:42   payload   (leaf only — caller-defined index)

#include <cstdint>
#include <vector>

namespace su {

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

inline Node make_inner(int instr, bool comm, int li, int ri) {
    return ((uint64_t)(comm ? 1u : 0u)     << ND_FLAG_SH)  |
           ((uint64_t)(unsigned(instr) & 0x3FFu)  << ND_INSTR_SH)  |
           ((uint64_t)(unsigned(li)    & 0xFFFu)  << ND_LEFT_SH)   |
           ((uint64_t)(unsigned(ri)    & 0xFFFu)  << ND_RIGHT_SH);
}

// Leaf where payload indexes into caller's vars[] array (non-constant value).
inline Node make_leaf_reg(int payload) {
    return 0x1ull | ((uint64_t)(unsigned(payload) & 0x3FFFFFu) << ND_PAYLOAD_SH);
}

// Leaf where payload indexes into caller's imms[] array (constant value).
inline Node make_leaf_imm(int payload) {
    return 0x3ull | ((uint64_t)(unsigned(payload) & 0x3FFFFFu) << ND_PAYLOAD_SH);
}

// ── Core algorithm ────────────────────────────────────────────────────────────

// LABEL: Assign Sethi-Ullman register-need labels bottom-up.
// is_left = true for the root call; false for right-child recursive calls.
// Returns the label assigned to arena[root_idx].
int su_label(int root_idx, bool is_left, std::vector<Node> &arena);

// FLIP: Reorder children of commutative nodes so the heavier subtree is on
// the left (evaluated first → lower peak register pressure).
// Returns the number of child-pair swaps made.
int flip_commutative(int root_idx, std::vector<Node> &arena);

} // namespace su
