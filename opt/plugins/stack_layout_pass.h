#pragma once
// opt/plugins/stack_layout_pass.h — IR-level stack layout optimization pass.
//
// Reorders alloca declarations so that frequently co-accessed local variables
// are placed adjacent in memory, improving cache behaviour.
//
// The ordering is computed by a Maximum Weight Path Cover (MWPC) on the
// co-access graph of alloca objects (opt/algorithms/mwpc.h).  Edge weights
// represent how often two allocas are accessed consecutively.
//
// Registered as "stack-layout" in the New Pass Manager pipeline.

#include "llvm/IR/Function.h"
#include "llvm/IR/PassManager.h"

struct StackLayoutPass : public llvm::PassInfoMixin<StackLayoutPass> {
    llvm::PreservedAnalyses run(llvm::Function &F,
                                llvm::FunctionAnalysisManager &FAM);
};
