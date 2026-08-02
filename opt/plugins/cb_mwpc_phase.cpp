// opt/plugins/cb_mwpc_phase.cpp — MWPC frame layout phase (diagnostic).
//
// Computes the Maximum-Weight-Path-Cover-optimal adjacency order for the
// function's (non-fixed, live) frame objects, using the same isolated
// mwpc:: algorithm as the IR-level stack-layout pass
// (opt/algorithms/mwpc.h) — but does NOT rewrite the layout here.
//
// Why diagnostic-only: by the time a RegisterRegAlloc plugin runs, frame
// object identity/creation order was already fixed during instruction
// selection, and PrologEpilogInserter (which runs after regalloc)
// recomputes every live object's final offset unconditionally in that
// creation order. There is no public MachineFrameInfo API to make a
// *different* order stick after the fact, short of overriding the target's
// TargetFrameLowering::orderFrameObjects — out of scope for a portable
// regalloc plugin. The lever that actually works for this heuristic is
// upstream, at the IR level, in opt/plugins/stack_layout_pass.cpp (alloca
// order there generally does propagate 1:1 into frame-object creation
// order). This phase exists so a mismatch against that IR-level result is
// still visible in logs, even though it isn't re-applied here.

#include "opt/plugins/cb_phases.h"
#include "opt/algorithms/mwpc.h"

#include "llvm/CodeGen/MachineFrameInfo.h"
#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/MachineOperand.h"
#include "llvm/Support/raw_ostream.h"

#include <unordered_map>
#include <vector>

using namespace llvm;

void cb_apply_mwpc_frame_layout(MachineFunction &MF) {
    MachineFrameInfo &MFI = MF.getFrameInfo();

    std::unordered_map<int, int> fi_to_local; // frame index -> compact id
    std::vector<int> local_to_fi;
    for (int fi = MFI.getObjectIndexBegin(), e = MFI.getObjectIndexEnd(); fi < e; ++fi) {
        if (MFI.isFixedObjectIndex(fi) || MFI.isDeadObjectIndex(fi))
            continue;
        fi_to_local[fi] = (int)local_to_fi.size();
        local_to_fi.push_back(fi);
    }
    if (local_to_fi.size() < 2)
        return;

    std::vector<int> seq;
    for (MachineBasicBlock &MBB : MF) {
        for (MachineInstr &MI : MBB) {
            for (const MachineOperand &MO : MI.operands()) {
                if (!MO.isFI())
                    continue;
                auto it = fi_to_local.find(MO.getIndex());
                if (it != fi_to_local.end())
                    seq.push_back(it->second);
            }
        }
    }

    auto edges = mwpc::build_access_graph((int)local_to_fi.size(), seq);
    auto order = mwpc::solve((int)local_to_fi.size(), edges);

    int mismatches = 0;
    for (size_t i = 0; i < order.size(); ++i)
        if (order[i] != (int)i)
            ++mismatches;

    errs() << "[cb-mwpc] " << MF.getName() << ": " << local_to_fi.size()
           << " frame objects, ideal-vs-actual order mismatches: " << mismatches
           << " (informational only — enforced upstream by stack-layout, "
              "not rewritten here; see cb_mwpc_phase.cpp)\n";
}
