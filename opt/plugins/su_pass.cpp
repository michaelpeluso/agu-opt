// opt/plugins/su_pass.cpp — Sethi-Ullman algebraic optimization pass.
//
// Thin LLVM adapter: the actual tree-building, labeling, and flip logic all
// live in opt/algorithms/sethi_ullman.h (su::build_tree, su::su_label,
// su::flip_commutative) and are unit-testable with no LLVM dependency. This
// file only supplies the LLVM-specific accessor callbacks and writes the
// resulting child order back onto real instructions.
//
// Registered as "alg-opt" in the New Pass Manager pipeline. Reports the
// number of operand swaps performed:
//   errs() << "[alg-opt] " << F.getName() << ": swapped: " << n << "\n";

#include "opt/plugins/su_pass.h"
#include "opt/algorithms/sethi_ullman.h"

#include "llvm/IR/Instructions.h"
#include "llvm/Support/raw_ostream.h"

#include <unordered_map>
#include <vector>

using namespace llvm;

namespace {

// LLVM-specific accessors handed to su::build_tree(); every one of these is
// a one-line fact about LLVM IR, not an algorithm decision.
const std::function<bool(Value *)> kIsBinary = [](Value *V) {
    return isa<BinaryOperator>(V);
};
const std::function<bool(Value *)> kIsCommutative = [](Value *V) {
    return cast<BinaryOperator>(V)->isCommutative();
};
const std::function<bool(Value *)> kIsSingleOwner = [](Value *V) {
    return V->hasOneUse();
};
const std::function<bool(Value *)> kIsConstant = [](Value *V) {
    return isa<Constant>(V);
};
const std::function<Value *(Value *)> kLeftOf = [](Value *V) {
    return cast<BinaryOperator>(V)->getOperand(0);
};
const std::function<Value *(Value *)> kRightOf = [](Value *V) {
    return cast<BinaryOperator>(V)->getOperand(1);
};

} // namespace

PreservedAnalyses AlgOptPass::run(Function &F, FunctionAnalysisManager &) {
    int swapped = 0;

    for (BasicBlock &BB : F) {
        for (Instruction &I : BB) {
            auto *Root = dyn_cast<BinaryOperator>(&I);
            if (!Root || !Root->isCommutative())
                continue;

            std::vector<su::Node> arena;
            std::vector<Value *>  instrs, leaves;
            std::unordered_map<Value *, int> memo;

            int root = su::build_tree<Value *>(
                Root, arena, instrs, leaves, memo,
                kIsBinary, kIsCommutative, kIsSingleOwner, kIsConstant,
                kLeftOf, kRightOf);

            su::su_label(root, /*is_left=*/true, arena);
            su::flip_commutative(root, arena);

            // Write the (possibly flipped) child order back onto every
            // commutative inner node's real operands. Safe to repeat: a
            // node revisited from an enclosing root's own build() just
            // reconfirms the same order and isn't double-counted below.
            auto valueOf = [&](int child) -> Value * {
                su::Node c = arena[child];
                return su::nd_is_leaf(c) ? leaves[su::nd_payload(c)]
                                         : instrs[su::nd_instr(c)];
            };
            for (su::Node node : arena) {
                if (su::nd_is_leaf(node) || !su::nd_flag(node))
                    continue;
                auto *BO = cast<BinaryOperator>(instrs[su::nd_instr(node)]);
                Value *newLHS = valueOf(su::nd_left(node));
                Value *newRHS = valueOf(su::nd_right(node));
                if (BO->getOperand(0) != newLHS || BO->getOperand(1) != newRHS) {
                    BO->setOperand(0, newLHS);
                    BO->setOperand(1, newRHS);
                    ++swapped;
                }
            }
        }
    }

    errs() << "[alg-opt] " << F.getName() << ": swapped: " << swapped << "\n";
    return PreservedAnalyses::all();
}
