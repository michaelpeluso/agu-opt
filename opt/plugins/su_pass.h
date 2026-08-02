#pragma once
// opt/plugins/su_pass.h — IR-level algebraic optimization pass.
//
// Implements Sethi-Ullman (1970) operand reordering: for every commutative
// instruction, place the heavier (higher-label) subtree as the left operand
// so that the deepest expression tree is evaluated first, minimizing the
// number of registers needed.
//
// Algorithm lives in opt/algorithms/sethi_ullman.h (su::su_label,
// su::flip_commutative).  This file is the thin LLVM NPM adapter.
//
// Registered as "alg-opt" in the New Pass Manager pipeline.

#include "llvm/IR/Function.h"
#include "llvm/IR/PassManager.h"

struct AlgOptPass : public llvm::PassInfoMixin<AlgOptPass> {
    llvm::PreservedAnalyses run(llvm::Function &F,
                                llvm::FunctionAnalysisManager &FAM);
};
