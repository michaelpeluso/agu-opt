#pragma once
// opt/plugins/cb_phases.h — interface between cb_regalloc_plugin.cpp and
// its two machine-level helper phases.
//
// cb_mwpc_phase.cpp  — reports the MWPC-ideal frame-object adjacency order
//                      (diagnostic; the effective lever for this heuristic
//                      is the IR-level stack-layout pass — see that file's
//                      header comment for why).
// cb_irc_phase.cpp   — runs George-Appel IRC coalescing over the CB
//                      interference graph; returns a Union-Find structure
//                      encoding which virtual registers may share a physreg.

#include "opt/algorithms/cb_coloring.h"
#include "opt/algorithms/irc_coalesce.h"

#include <functional>
#include <unordered_map>
#include <vector>

namespace llvm { class MachineFunction; }

// Reports the MWPC-optimal frame-object order for MF; does not rewrite it
// (see cb_mwpc_phase.cpp). Kept as a MachineFunction-level pass point so
// mismatches against the IR-level stack-layout pass are visible in logs.
void cb_apply_mwpc_frame_layout(llvm::MachineFunction &MF);

// Result of the IRC coalescing phase.
//   uf              — find(i) == find(j) means nodes i and j were coalesced
//                     and should share a physical register if possible.
//   phys_affinities — (node, physreg id) pairs from COPYs between a virtual
//                     register and a physical one (George & Appel 1996 §6,
//                     precolored coalescing — expressed as color preferences
//                     since physregs are not nodes in this graph).  Feed to
//                     cb::build_color_hints.
struct CBIrcResult {
    irc::UF uf;
    std::vector<std::pair<unsigned, unsigned>> phys_affinities;
    int coalesced = 0;   // vreg-vreg pairs successfully coalesced
};

// Run IRC coalescing over the interference graph built from LiveIntervals.
// n            — number of nodes in `nodes`
// nodes        — interference graph (built by cb_regalloc_plugin::buildIG)
// vreg_to_node — maps vreg Register id → node index in `nodes`
// get_k        — number of available physical registers for a given node's
//                register class (same callback shape as cb::simplify_and_push)
CBIrcResult cb_irc_coalesce(llvm::MachineFunction &MF, int n,
                            std::vector<cb::IGNode>                &nodes,
                            std::unordered_map<unsigned, unsigned>  &vreg_to_node,
                            const std::function<unsigned(unsigned)> &get_k);
