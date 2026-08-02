// opt/plugins/cb_irc_phase.cpp — IRC coalescing phase.
//
// Thin LLVM adapter: graph construction (irc::from_adjacency) and the
// Briggs/George conservative tests + coalescing (irc::coalesce_pairs) live
// in opt/algorithms/irc_coalesce.h. This file only walks MachineInstrs for
// COPY instructions and sorts them into two buckets:
//
//   vreg ↔ vreg  — candidate pairs for conservative coalescing
//                  (skipping cross-register-class pairs, which could never
//                  share a physreg anyway).
//   vreg ↔ phys  — affinity pairs (George & Appel 1996 §6, coalescing with
//                  precolored nodes).  Physregs are not nodes in this graph,
//                  so these are returned as (node, physreg) preferences and
//                  turned into coloring hints via cb::build_color_hints;
//                  LiveRegMatrix remains the source of truth at assign time.
//
// At -O1 LLVM's own RegisterCoalescer runs before regalloc and merges most
// vreg-vreg copies, so the affinity bucket is usually the larger one.

#include "opt/plugins/cb_phases.h"

#include "llvm/CodeGen/MachineFunction.h"
#include "llvm/CodeGen/MachineInstr.h"
#include "llvm/CodeGen/MachineOperand.h"
#include "llvm/CodeGen/MachineRegisterInfo.h"

using namespace llvm;

CBIrcResult cb_irc_coalesce(
    MachineFunction &MF,
    int n,
    std::vector<cb::IGNode> &nodes,
    std::unordered_map<unsigned, unsigned>  &vreg_to_node,
    const std::function<unsigned(unsigned)> &get_k
) {
    CBIrcResult res{irc::UF(n), {}, 0};
    if (n == 0)
        return res;

    const MachineRegisterInfo &MRI = MF.getRegInfo();

    auto node_of = [&](Register r) -> int {
        auto it = vreg_to_node.find(r.id());
        return it == vreg_to_node.end() ? -1 : (int)it->second;
    };

    std::vector<std::pair<uint16_t, uint16_t>> copies;
    for (MachineBasicBlock &MBB : MF) {
        for (MachineInstr &MI : MBB) {
            if (!MI.isCopy())
                continue;
            const MachineOperand &Dst = MI.getOperand(0);
            const MachineOperand &Src = MI.getOperand(1);
            if (!Dst.isReg() || !Src.isReg())
                continue;
            Register dr = Dst.getReg(), sr = Src.getReg();

            if (dr.isVirtual() && sr.isVirtual()) {
                int dn = node_of(dr), sn = node_of(sr);
                if (dn < 0 || sn < 0)
                    continue;
                // Cross-class pairs could never share a physreg.
                if (MRI.getRegClass(dr) != MRI.getRegClass(sr))
                    continue;
                copies.emplace_back((uint16_t)dn, (uint16_t)sn);
            } else if (dr.isVirtual() != sr.isVirtual()) {
                Register vr   = dr.isVirtual() ? dr : sr;
                Register phys = dr.isVirtual() ? sr : dr;
                int vn = node_of(vr);
                if (vn >= 0)
                    res.phys_affinities.emplace_back((unsigned)vn, phys.id());
            }
        }
    }

    if (!copies.empty()) {
        irc::InterferenceGraph g = irc::from_adjacency(n, [&](int i) {
            return nodes[i].adj;
        });
        // Single unified register class in this pipeline (PLAN.md §1) — k is
        // uniform across nodes, so any node's class size is representative.
        res.coalesced = irc::coalesce_pairs(g, res.uf, copies, (int)get_k(0));
    }
    return res;
}
