// opt/plugins/cb_regalloc_plugin.cpp — Chaitin-Briggs register allocator plugin.
//
// LLVM machine-level RegisterRegAlloc plugin.  Load via clang:
//   clang-17 -O1 -Xclang -load -Xclang ./libCBRegAllocPlugin.so \
//            -mllvm -regalloc=cb  input.ll -o output
//
// Thin LLVM adapter: interference-graph construction
// (cb::build_interference_graph), the simplify/select worklist
// (cb::simplify_and_push, cb::select_and_assign), color-preference
// propagation (cb::build_color_hints), and IRC coalescing (cb_irc_phase.cpp
// over irc::coalesce_pairs) all live in opt/algorithms/.  This file supplies
// the LiveIntervals-based interference predicate, the tryColor/on_spill
// callbacks that consult LiveRegMatrix/VirtRegMap, and spill-code insertion.
//
// Structure per Briggs et al. 1994 Figure 4 — iterate until no spills:
//   build → coalesce (IRC) → simplify (optimistic push) → select
//   → if any node failed to color: insert spill code (LLVM's InlineSpiller,
//     the same mechanism RegAllocBasic/Greedy use), which replaces the
//     spilled range with short reload/store ranges, then rebuild and repeat.
//
// The previous revision recorded VRM->assignVirt2StackSlot for uncolorable
// vregs and inserted no spill code at all; VirtRegRewriter then emitted
// garbage physregs and clang crashed in Machine Copy Propagation on any
// function with real register pressure.  Spill insertion is the allocator's
// job in LLVM's optimized pipeline.
//
// -mllvm -cb-k=N caps the register budget below the target's real
// allocatable class size (the pipeline's --k experiment); 0 = use the
// target's actual allocation order unrestricted.

#include "opt/plugins/cb_phases.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/Analysis/AliasAnalysis.h"
#include "llvm/CodeGen/CalcSpillWeights.h"
#include "llvm/CodeGen/LiveIntervals.h"
#include "llvm/CodeGen/LiveRangeEdit.h"
#include "llvm/CodeGen/LiveRegMatrix.h"
#include "llvm/CodeGen/LiveStacks.h"
#include "llvm/CodeGen/MachineBlockFrequencyInfo.h"
#include "llvm/CodeGen/MachineDominators.h"
#include "llvm/CodeGen/MachineFunctionPass.h"
#include "llvm/CodeGen/MachineLoopInfo.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"
#include "llvm/CodeGen/RegAllocRegistry.h"
#include "llvm/CodeGen/RegisterClassInfo.h"
#include "llvm/CodeGen/SlotIndexes.h"
#include "llvm/CodeGen/Spiller.h"
#include "llvm/CodeGen/VirtRegMap.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/raw_ostream.h"

#include <memory>
#include <stack>
#include <unordered_map>
#include <vector>

using namespace llvm;

static cl::opt<unsigned> CBRegBudget(
    "cb-k",
    cl::desc("Register budget for the CB allocator (0 = use the target's "
             "real allocatable class size)"),
    cl::init(0));

// Safety valve for the build→select→spill→rebuild loop; real functions
// converge in 2-3 rounds because spilling replaces long ranges with
// short ones that color easily.
static constexpr int kMaxRounds = 16;

// ---------------------------------------------------------------------------
// Pass class
// ---------------------------------------------------------------------------

class ChaitinBriggsRegAlloc : public MachineFunctionPass {
public:
    static char ID;
    ChaitinBriggsRegAlloc() : MachineFunctionPass(ID) {}

    StringRef getPassName() const override {
        return "Chaitin-Briggs Optimistic-Coloring Register Allocator";
    }

    void getAnalysisUsage(AnalysisUsage &AU) const override {
        AU.setPreservesCFG();
        AU.addRequired<AAResultsWrapperPass>();
        AU.addPreserved<AAResultsWrapperPass>();
        AU.addRequired<LiveIntervals>();            AU.addPreserved<LiveIntervals>();
        AU.addPreserved<SlotIndexes>();
        AU.addRequired<LiveStacks>();               AU.addPreserved<LiveStacks>();
        AU.addRequired<MachineBlockFrequencyInfo>(); AU.addPreserved<MachineBlockFrequencyInfo>();
        AU.addRequired<MachineDominatorTree>();     AU.addPreserved<MachineDominatorTree>();
        AU.addRequired<MachineLoopInfo>();          AU.addPreserved<MachineLoopInfo>();
        AU.addRequired<VirtRegMap>();               AU.addPreserved<VirtRegMap>();
        AU.addRequired<LiveRegMatrix>();            AU.addPreserved<LiveRegMatrix>();
        MachineFunctionPass::getAnalysisUsage(AU);
    }

    bool runOnMachineFunction(MachineFunction &MF) override;

private:
    MachineRegisterInfo *MRI = nullptr;
    LiveIntervals       *LIS = nullptr;
    LiveRegMatrix       *LRM = nullptr;
    VirtRegMap          *VRM = nullptr;
    RegisterClassInfo    RCI;

    // Rebuilt every round: node idx ↔ vreg, and the CB interference graph.
    std::vector<Register>                  vregs;
    std::vector<cb::IGNode>                nodes;
    std::unordered_map<unsigned, unsigned> vreg_to_node;

    void buildIG();
    ArrayRef<MCPhysReg> allocOrder(unsigned idx);
};

char ChaitinBriggsRegAlloc::ID = 0;

// ---------------------------------------------------------------------------
// buildIG — one IGNode per still-unassigned vreg; the O(n^2) pairwise overlap
// scan lives in cb::build_interference_graph (opt/algorithms/) — this only
// supplies the LiveInterval::overlaps predicate.
// ---------------------------------------------------------------------------

void ChaitinBriggsRegAlloc::buildIG() {
    vregs.clear();
    vreg_to_node.clear();

    for (unsigned i = 0, e = MRI->getNumVirtRegs(); i < e; ++i) {
        Register vr = Register::index2VirtReg(i);
        if (!LIS->hasInterval(vr) || MRI->reg_nodbg_empty(vr))
            continue;
        if (VRM->hasPhys(vr))   // assigned in an earlier round
            continue;
        vreg_to_node[vr.id()] = (unsigned)vregs.size();
        vregs.push_back(vr);
    }

    nodes = cb::build_interference_graph((int)vregs.size(), [&](int i, int j) {
        return LIS->getInterval(vregs[i]).overlaps(LIS->getInterval(vregs[j]));
    });
}

// Allocation order for a node's register class, truncated to the -cb-k
// budget when one is set.
ArrayRef<MCPhysReg> ChaitinBriggsRegAlloc::allocOrder(unsigned idx) {
    const TargetRegisterClass *RC = MRI->getRegClass(vregs[idx]);
    ArrayRef<MCPhysReg> order = RCI.getOrder(RC);
    if (CBRegBudget != 0 && CBRegBudget < order.size())
        order = order.take_front(CBRegBudget);
    return order;
}

// ---------------------------------------------------------------------------
// Main allocation function
// ---------------------------------------------------------------------------

bool ChaitinBriggsRegAlloc::runOnMachineFunction(MachineFunction &MF) {
    MRI = &MF.getRegInfo();
    LIS = &getAnalysis<LiveIntervals>();
    LRM = &getAnalysis<LiveRegMatrix>();
    VRM = &getAnalysis<VirtRegMap>();
    RCI.runOnMachineFunction(MF);
    MRI->freezeReservedRegs(MF);

    // Spill machinery (shared with LLVM's own allocators): spill weights
    // give Briggs' cost estimate (loop-depth-weighted def/use frequency),
    // and InlineSpiller performs the actual store/reload insertion.
    VirtRegAuxInfo VRAI(MF, *LIS, *VRM,
                        getAnalysis<MachineLoopInfo>(),
                        getAnalysis<MachineBlockFrequencyInfo>());
    VRAI.calculateSpillWeightsAndHints();
    std::unique_ptr<Spiller> spiller(
        createInlineSpiller(*this, MF, *VRM, VRAI));
    SmallPtrSet<MachineInstr *, 32> DeadRemats;

    // Phase 1: MWPC frame layout report (cb_mwpc_phase.cpp).
    cb_apply_mwpc_frame_layout(MF);

    int totalSpilled = 0, totalCoalesced = 0, hintColored = 0, rounds = 0;

    // Briggs Figure 4: build → coalesce → simplify → select → spill → repeat.
    while (true) {
        if (++rounds > kMaxRounds)
            report_fatal_error("cb-regalloc: allocation did not converge on " +
                               MF.getName());

        // Phase 2: interference graph over still-unassigned vregs.
        buildIG();
        if (nodes.empty())
            break;

        auto get_k = [&](unsigned idx) -> unsigned {
            return (unsigned)allocOrder(idx).size();
        };
        auto get_cost = [&](unsigned idx) -> float {
            return LIS->getInterval(vregs[idx]).weight();
        };

        // Phase 3: IRC coalescing + physreg affinities (cb_irc_phase.cpp).
        CBIrcResult ircRes = cb_irc_coalesce(MF, (int)nodes.size(), nodes,
                                             vreg_to_node, get_k);
        totalCoalesced += ircRes.coalesced;

        auto class_of = [&](unsigned n) -> unsigned {
            return ircRes.uf.find((uint16_t)n);
        };
        std::vector<std::vector<unsigned>> hints =
            cb::build_color_hints((int)nodes.size(), ircRes.phys_affinities,
                                  class_of);

        // Colors already assigned to members of each coalesce class this
        // round, so later-popped members reuse them (kills the copy).
        std::unordered_map<unsigned, MCPhysReg> classColor;

        auto tryAssign = [&](unsigned idx, MCPhysReg phys,
                             ArrayRef<MCPhysReg> order) -> bool {
            if (!llvm::is_contained(order, phys))
                return false;
            LiveInterval &LI = LIS->getInterval(vregs[idx]);
            if (LRM->checkInterference(LI, phys) != LiveRegMatrix::IK_Free)
                return false;
            LRM->assign(LI, phys);
            classColor.emplace(class_of(idx), phys);
            return true;
        };

        auto tryColor = [&](unsigned idx) -> bool {
            ArrayRef<MCPhysReg> order = allocOrder(idx);

            // 1. Physreg copy affinities (George & Appel §6 precolored
            //    coalescing, as preferences) — identity copies if honored.
            for (unsigned c : hints[idx])
                if (tryAssign(idx, (MCPhysReg)c, order)) { ++hintColored; return true; }

            // 2. Color already given to a coalesced-class partner.
            auto it = classColor.find(class_of(idx));
            if (it != classColor.end() && tryAssign(idx, it->second, order))
                return true;

            // 3. First fit over the (budget-capped) allocation order.
            for (MCPhysReg phys : order)
                if (tryAssign(idx, phys, order))
                    return true;
            return false;
        };

        // Phases 4-5: optimistic simplify + select.
        std::vector<Register> toSpill;
        auto on_spill = [&](unsigned idx) { toSpill.push_back(vregs[idx]); };

        std::stack<unsigned> stk;
        cb::simplify_and_push(nodes, stk, get_k, get_cost);
        cb::select_and_assign(nodes, stk, tryColor, on_spill);

        if (toSpill.empty())
            break;

        // Spill code insertion: replace each uncolorable range with short
        // ranges around its defs/uses, then rebuild and recolor.
        for (Register vr : toSpill) {
            LiveInterval &LI = LIS->getInterval(vr);
            if (!LI.isSpillable())
                report_fatal_error("cb-regalloc: ran out of registers on " +
                                   MF.getName());
            SmallVector<Register, 4> newVRegs;
            LiveRangeEdit LRE(&LI, newVRegs, MF, *LIS, VRM,
                              /*Delegate=*/nullptr, &DeadRemats);
            spiller->spill(LRE);
            ++totalSpilled;
        }
    }

    spiller->postOptimization();
    for (MachineInstr *MI : DeadRemats)
        MI->eraseFromParent();

    errs() << "[cb-regalloc] " << MF.getName() << ": "
           << MRI->getNumVirtRegs() << " vregs, "
           << totalSpilled << " spilled, "
           << rounds << " rounds, "
           << totalCoalesced << " coalesced, "
           << hintColored << " hint-colored\n";
    return true;
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

static FunctionPass *createCBRegAlloc() { return new ChaitinBriggsRegAlloc(); }
static RegisterRegAlloc cbRegAllocEntry(
    "cb",
    "Chaitin-Briggs optimistic-coloring register allocator",
    createCBRegAlloc);
