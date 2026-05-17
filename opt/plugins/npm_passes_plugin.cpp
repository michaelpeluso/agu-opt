// opt/plugins/npm_passes_plugin.cpp — LLVM New Pass Manager plugin.
//
// Registers two IR-level optimization passes under the LLVM plugin interface:
//
//   alg-opt      Sethi-Ullman (1970) operand reordering.
//                Reorders commutative operands so the heavier expression
//                subtree is evaluated first, minimising peak register pressure.
//
//   irc-coalesce George-Appel (1996) copy elimination.
//                Removes identity arithmetic (%x = %y + 0, %x = %y * 1) and
//                single-predecessor PHIs — the IR-level equivalent of IRC
//                coalescing — reducing the number of live values before regalloc.
//
// Load at compile time via opt:
//   opt-17 --load-pass-plugin=./libNPMPassesPlugin.so \
//          --passes="mem2reg,alg-opt,irc-coalesce" input.ll -S -o output.ll
//
// Or via clang (IR-level plugin):
//   clang-17 -fpass-plugin=./libNPMPassesPlugin.so \
//            -mllvm -passes="alg-opt,irc-coalesce" ...
//
// Pure algorithm implementations live in opt/algorithms/; this file is
// only the LLVM adapter layer.

#include "llvm/IR/Constants.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/PassManager.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/Support/raw_ostream.h"

#include "opt/algorithms/sethi_ullman.h"
#include "opt/algorithms/mwpc.h"

#include <cassert>
#include <unordered_map>
#include <vector>

using namespace llvm;

// ============================================================================
// AlgOptPass — Sethi-Ullman operand reordering
// ============================================================================

struct AlgOptPass : PassInfoMixin<AlgOptPass> {

    // ── Tree context for one expression tree ──────────────────────────────────
    // vars[]  : non-constant leaf values (Value*)
    // imms[]  : constant leaf values (ConstantInt*)
    // cache[] : instr_index → arena index; -1 = not yet built
    struct TreeCtx {
        std::vector<su::Node>    arena;
        std::vector<Value*>      vars;
        std::vector<ConstantInt*> imms;
        std::vector<int>         cache;
    };

    // ── BUILD phase ───────────────────────────────────────────────────────────
    // Recursively constructs the expression tree for `V`.
    // `single_use_defs` maps a Value* to its index in instr_list when it is a
    // BinaryOperator defined in the current BB with exactly one use.
    static int build_tree(
            Value *V,
            const std::unordered_map<Value*, int> &single_use_defs,
            const std::vector<BinaryOperator*> &instr_list,
            TreeCtx &ctx) {

        auto it = single_use_defs.find(V);
        if (it == single_use_defs.end()) {
            // Leaf node.
            if (auto *C = dyn_cast<ConstantInt>(V)) {
                int idx = (int)ctx.arena.size();
                assert(idx < (1 << 22));
                ctx.arena.push_back(su::make_leaf_imm((int)ctx.imms.size()));
                ctx.imms.push_back(C);
                return idx;
            } else {
                int idx = (int)ctx.arena.size();
                assert(idx < (1 << 22));
                ctx.arena.push_back(su::make_leaf_reg((int)ctx.vars.size()));
                ctx.vars.push_back(V);
                return idx;
            }
        }

        int instr_idx = it->second;
        if (ctx.cache[instr_idx] != -1) return ctx.cache[instr_idx];

        int root_idx = (int)ctx.arena.size();
        assert(root_idx < (1 << 12));
        ctx.cache[instr_idx] = root_idx;
        ctx.arena.push_back(0); // placeholder; filled after children

        BinaryOperator *BO = instr_list[instr_idx];
        int child_idx[2] = {0, 0};
        for (int side = 0; side < 2; ++side) {
            child_idx[side] = build_tree(BO->getOperand(side),
                                         single_use_defs, instr_list, ctx);
        }
        ctx.arena[root_idx] = su::make_inner(instr_idx, BO->isCommutative(),
                                              child_idx[0], child_idx[1]);
        return root_idx;
    }

    // ── WRITE phase ───────────────────────────────────────────────────────────
    // Walk the reordered tree and apply operand swaps to the IR instructions.
    static void write_tree(int root_idx,
                           const std::vector<BinaryOperator*> &instr_list,
                           TreeCtx &ctx) {
        auto child_val = [&](int ci) -> Value* {
            su::Node c = ctx.arena[ci];
            if (su::nd_is_leaf(c))
                return su::nd_flag(c) ? (Value*)ctx.imms[su::nd_payload(c)]
                                      : ctx.vars[su::nd_payload(c)];
            return instr_list[su::nd_instr(c)];
        };

        std::vector<int> stk = {root_idx};
        while (!stk.empty()) {
            int ni = stk.back(); stk.pop_back();
            su::Node n = ctx.arena[ni];
            if (su::nd_is_leaf(n)) continue;

            Value *v0 = child_val(su::nd_left(n));
            Value *v1 = child_val(su::nd_right(n));
            BinaryOperator *BO = instr_list[su::nd_instr(n)];
            BO->setOperand(0, v0);
            BO->setOperand(1, v1);

            stk.push_back(su::nd_left(n));
            stk.push_back(su::nd_right(n));
        }
    }

    // ── Per-basic-block pass ──────────────────────────────────────────────────
    static int process_block(BasicBlock &BB) {
        // Collect BinaryOperators in program order.
        std::vector<BinaryOperator*> instr_list;
        std::unordered_map<Value*, int> instr_to_idx;
        for (auto &I : BB) {
            if (auto *BO = dyn_cast<BinaryOperator>(&I)) {
                instr_to_idx[BO] = (int)instr_list.size();
                instr_list.push_back(BO);
            }
        }
        if (instr_list.empty()) return 0;

        // Mark BinaryOperators with exactly one use that is also a
        // BinaryOperator in the same BB — they can be inlined as subtrees.
        std::unordered_map<Value*, int> single_use_defs;
        for (auto [V, idx] : instr_to_idx) {
            if (V->hasOneUse()) {
                auto *user = dyn_cast<BinaryOperator>(*V->user_begin());
                if (user && instr_to_idx.count(user))
                    single_use_defs[V] = idx;
            }
        }

        TreeCtx ctx;
        ctx.arena.reserve(2 * instr_list.size() + 4);
        ctx.vars.reserve(instr_list.size());
        ctx.cache.assign(instr_list.size(), -1);

        int total_swaps = 0;

        for (int i = 0; i < (int)instr_list.size(); ++i) {
            BinaryOperator *BO = instr_list[i];

            // Skip instructions that are subtrees of another root.
            if (single_use_defs.count(BO)) continue;

            ctx.arena.clear();
            ctx.vars.clear();
            ctx.imms.clear();
            std::fill(ctx.cache.begin(), ctx.cache.end(), -1);

            int root_idx = build_tree(BO, single_use_defs, instr_list, ctx);

            su::su_label(root_idx, /*is_left=*/true, ctx.arena);
            int flips = su::flip_commutative(root_idx, ctx.arena);

            if (flips > 0) {
                su::su_label(root_idx, true, ctx.arena); // re-label
                write_tree(root_idx, instr_list, ctx);
                total_swaps += flips;
            }
        }
        return total_swaps;
    }

    PreservedAnalyses run(Function &F, FunctionAnalysisManager &) {
        int swaps = 0;
        for (auto &BB : F)
            swaps += process_block(BB);

        if (swaps)
            errs() << "[alg-opt] " << F.getName()
                   << ": swapped: " << swaps << "\n";

        return swaps ? PreservedAnalyses::none() : PreservedAnalyses::all();
    }
};

// ============================================================================
// IRCCoalescePass — IR-level copy elimination
// ============================================================================
//
// Finds identity arithmetic that is semantically a copy and eliminates it:
//   %x = add %y, 0   →  replaceAllUsesWith(%y), erase %x
//   %x = mul %y, 1   →  replaceAllUsesWith(%y), erase %x
//   %x = or  %y, 0   →  replaceAllUsesWith(%y), erase %x
//   %x = phi [%y, _] →  replaceAllUsesWith(%y), erase %x  (single predecessor)
//
// In LLVM SSA, eliminating a trivial copy is always safe: the source value
// dominates the definition point of the copy, and hence all its uses.  No
// interference graph check is required at the IR level.  The full Briggs/George
// analysis in opt/algorithms/irc_coalesce.h is reserved for machine-level
// coalescing where physical register interference matters.

struct IRCCoalescePass : PassInfoMixin<IRCCoalescePass> {

    // Return the unique non-trivial source if I is an identity copy, else null.
    static Value *get_copy_src(Instruction &I) {
        // Single-predecessor PHI.
        if (auto *PHI = dyn_cast<PHINode>(&I)) {
            if (PHI->getNumIncomingValues() == 1)
                return PHI->getIncomingValue(0);
            return nullptr;
        }

        auto *BO = dyn_cast<BinaryOperator>(&I);
        if (!BO) return nullptr;

        auto is_zero = [](Value *V) -> bool {
            auto *C = dyn_cast<ConstantInt>(V);
            return C && C->isZero();
        };
        auto is_one = [](Value *V) -> bool {
            auto *C = dyn_cast<ConstantInt>(V);
            return C && C->isOne();
        };

        switch (BO->getOpcode()) {
        case Instruction::Add:
        case Instruction::Or:
            if (is_zero(BO->getOperand(1))) return BO->getOperand(0);
            if (is_zero(BO->getOperand(0))) return BO->getOperand(1);
            break;
        case Instruction::Mul:
            if (is_one(BO->getOperand(1))) return BO->getOperand(0);
            if (is_one(BO->getOperand(0))) return BO->getOperand(1);
            break;
        default:
            break;
        }
        return nullptr;
    }

    PreservedAnalyses run(Function &F, FunctionAnalysisManager &) {
        SmallVector<Instruction*, 16> to_erase;
        int eliminated = 0;

        for (auto &BB : F) {
            for (auto &I : BB) {
                Value *src = get_copy_src(I);
                if (src && src->getType() == I.getType()) {
                    I.replaceAllUsesWith(src);
                    to_erase.push_back(&I);
                    ++eliminated;
                }
            }
        }

        for (auto *I : to_erase) I->eraseFromParent();

        if (eliminated)
            errs() << "[irc-coalesce] " << F.getName()
                   << ": copies eliminated: " << eliminated << "\n";

        return eliminated ? PreservedAnalyses::none() : PreservedAnalyses::all();
    }
};

// ============================================================================
// StackLayoutPass — alloca reordering via greedy MWPC
// ============================================================================
//
// Builds an access graph from the function's load/store sequence: each alloca
// is a node, and an edge (u, v) accumulates weight for every consecutive access
// pair (u, v) in program order.  The greedy MWPC permutation (ported from
// hw4_ec.py :: build_mwpc) is then used to reorder the allocas in the entry
// block so that consecutively-accessed stack variables are adjacent in memory.

struct StackLayoutPass : PassInfoMixin<StackLayoutPass> {

    // Strip GEPs / bitcasts to find the underlying AllocaInst, if any.
    static AllocaInst *getBaseAlloca(Value *V) {
        while (V) {
            if (auto *AI = dyn_cast<AllocaInst>(V))       return AI;
            if (auto *GEP = dyn_cast<GetElementPtrInst>(V)) V = GEP->getPointerOperand();
            else if (auto *BC = dyn_cast<BitCastInst>(V))   V = BC->getOperand(0);
            else                                             return nullptr;
        }
        return nullptr;
    }

    PreservedAnalyses run(Function &F, FunctionAnalysisManager &) {
        // ── Step 1: collect allocas in the entry block ────────────────────────
        BasicBlock &entry = F.getEntryBlock();
        std::vector<AllocaInst *>          allocas;
        std::unordered_map<AllocaInst *, int> alloca_idx;
        for (auto &I : entry) {
            if (auto *AI = dyn_cast<AllocaInst>(&I)) {
                alloca_idx[AI] = (int)allocas.size();
                allocas.push_back(AI);
            }
        }
        if (allocas.size() < 2) return PreservedAnalyses::all();

        // ── Step 2: build access sequence (mirrors build_access_sequence) ─────
        // Record alloca index for each load/store in program order.
        std::vector<int> seq;
        for (auto &BB : F) {
            for (auto &I : BB) {
                Value *ptr = nullptr;
                if (auto *LI = dyn_cast<LoadInst>(&I))  ptr = LI->getPointerOperand();
                else if (auto *SI = dyn_cast<StoreInst>(&I)) ptr = SI->getPointerOperand();
                if (!ptr) continue;
                AllocaInst *AI = getBaseAlloca(ptr);
                if (!AI) continue;
                auto it = alloca_idx.find(AI);
                if (it != alloca_idx.end()) seq.push_back(it->second);
            }
        }
        if (seq.size() < 2) return PreservedAnalyses::all();

        // ── Step 3-4: build co-access graph and run greedy MWPC ─────────────────
        auto edges = mwpc::build_access_graph((int)allocas.size(), seq);
        if (edges.empty()) return PreservedAnalyses::all();

        std::vector<int> perm = mwpc::solve((int)allocas.size(), edges);

        // Skip if the permutation is already the identity.
        bool changed = false;
        for (int i = 0; i < (int)perm.size(); ++i)
            if (perm[i] != i) { changed = true; break; }
        if (!changed) return PreservedAnalyses::all();

        // ── Step 5: reorder allocas in the entry block ────────────────────────
        // Find the first non-alloca instruction as the insertion anchor.
        Instruction *anchor = nullptr;
        for (auto &I : entry)
            if (!isa<AllocaInst>(&I)) { anchor = &I; break; }

        if (anchor) {
            for (int idx : perm)
                allocas[idx]->moveBefore(anchor);
        }

        errs() << "[stack-layout] " << F.getName()
               << ": reordered " << allocas.size() << " allocas\n";
        return PreservedAnalyses::none();
    }
};

// ============================================================================
// Plugin registration
// ============================================================================

extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
    return {
        LLVM_PLUGIN_API_VERSION, "CourseOptPasses", LLVM_VERSION_STRING,
        [](PassBuilder &PB) {
            PB.registerPipelineParsingCallback(
                [](StringRef Name, FunctionPassManager &FPM,
                   ArrayRef<PassBuilder::PipelineElement>) -> bool {
                    if (Name == "alg-opt") {
                        FPM.addPass(AlgOptPass());
                        return true;
                    }
                    if (Name == "irc-coalesce") {
                        FPM.addPass(IRCCoalescePass());
                        return true;
                    }
                    if (Name == "stack-layout") {
                        FPM.addPass(StackLayoutPass());
                        return true;
                    }
                    return false;
                });
        }
    };
}
