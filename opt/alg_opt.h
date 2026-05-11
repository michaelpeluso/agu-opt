#pragma once
// opt/alg_opt.h — Algebraic optimizer: Sethi-Ullman operand reordering
//
// Operates on LLVM IR at the ir::Module level.
//
// For each basic block in each function, the pass:
//   1. Identifies chains of binary ops that form expression trees (def-use
//      links within the block).
//   2. Applies Sethi-Ullman labeling (bottom-up register-need numbers).
//   3. For commutative nodes (add, mul), swaps left/right operands when the
//      right subtree has a strictly greater label than the left, ensuring the
//      heavier operand is always evaluated first.
//
// The transformation is O(n) per expression tree — no permutation enumeration.
// Non-commutative ops (sub, sdiv) are left structurally unchanged; only their
// subtrees are relabeled.
//
// Returns the number of operand pairs that were swapped.

#include "ir/ir.h"

namespace opt {

int alg_opt(ir::Module& mod);

} // namespace opt
