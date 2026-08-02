// opt/plugins/stack_layout_pass.cpp — IR-level stack layout optimization pass.
//
// The algorithm (Maximum Weight Path Cover) is fully isolated in
// opt/algorithms/mwpc.h — this file only collects the co-access sequence
// from real IR and applies the returned permutation back onto real
// AllocaInsts.
//
// This IR-level reorder is the *effective* lever for stack layout in this
// pipeline: instruction selection generally carries alloca declaration
// order 1:1 into MachineFrameInfo object-creation order, and that creation
// order is what PrologEpilogInserter uses when it (unconditionally)
// recomputes every object's final offset after register allocation — by
// the time a machine-level pass runs, it's too late to change it (see
// opt/plugins/cb_mwpc_phase.cpp, which only reports on this instead of
// re-applying it).
//
// Reports the number of allocas reordered:
//   errs() << "[stack-layout] " << F.getName()
//          << ": allocas reordered: " << n << "\n";

#include "opt/plugins/stack_layout_pass.h"
#include "opt/algorithms/mwpc.h"

#include "llvm/ADT/DenseMap.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/Instructions.h"
#include "llvm/Support/raw_ostream.h"

#include <vector>

using namespace llvm;

PreservedAnalyses StackLayoutPass::run(Function &F, FunctionAnalysisManager &) {
    BasicBlock &Entry = F.getEntryBlock();
    std::vector<AllocaInst *> allocas;
    DenseMap<AllocaInst *, int> index_of;
    for (Instruction &I : Entry) {
        if (auto *AI = dyn_cast<AllocaInst>(&I)) {
            index_of[AI] = (int)allocas.size();
            allocas.push_back(AI);
        }
    }

    if (allocas.size() < 2) {
        errs() << "[stack-layout] " << F.getName() << ": allocas reordered: 0\n";
        return PreservedAnalyses::all();
    }

    // Co-access sequence: every load/store's pointer operand, resolved
    // through bitcasts/GEPs back to one of our allocas, in whole-function
    // program order (blocks in layout order — an approximation of true
    // control-flow order, adequate for this secondary/heuristic metric).
    std::vector<int> seq;
    for (BasicBlock &BB : F) {
        for (Instruction &I : BB) {
            Value *ptr = nullptr;
            if (auto *LI = dyn_cast<LoadInst>(&I))
                ptr = LI->getPointerOperand();
            else if (auto *SI = dyn_cast<StoreInst>(&I))
                ptr = SI->getPointerOperand();
            else
                continue;

            Value *obj = getUnderlyingObject(ptr);
            if (auto *AI = dyn_cast<AllocaInst>(obj)) {
                auto it = index_of.find(AI);
                if (it != index_of.end())
                    seq.push_back(it->second);
            }
        }
    }

    auto edges = mwpc::build_access_graph((int)allocas.size(), seq);
    auto order = mwpc::solve((int)allocas.size(), edges);

    int reordered = 0;
    for (size_t i = 0; i < order.size(); ++i)
        if (order[i] != (int)i)
            ++reordered;

    // Reinsert allocas in `order`, right before the first non-alloca
    // instruction in the entry block. Repeated moveBefore() with a single
    // fixed anchor reproduces `order` as the final relative sequence.
    Instruction *anchor = Entry.getTerminator();
    for (Instruction &I : Entry) {
        if (!isa<AllocaInst>(&I)) { anchor = &I; break; }
    }
    for (int idx : order)
        allocas[idx]->moveBefore(anchor);

    errs() << "[stack-layout] " << F.getName()
           << ": allocas reordered: " << reordered << "\n";
    return PreservedAnalyses::all();
}
