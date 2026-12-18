// src/ir/blocks.h
//
// ABSTRACT
//   Splits a function into basic blocks and links them into a control-flow
//   graph. Ported from the author's CS 6291 hw3 Python (detect_basic_blocks,
//   control_flow_graph).
//
//   Leader rules:
//   1. The first instruction starts a block.
//   2. An instruction after a label starts a block (it may be a jump target).
//   3. An instruction after a branch, goto or return starts a block.
//
//   CFG edges: a block ending in a jump links to each target's block, and to
//   the next block if the jump can fall through. Any other block links to the
//   block that follows it.
//
//   References:
//   Aho, Lam, Sethi & Ullman, "Compilers: Principles, Techniques, and Tools" (8.4)

#pragma once

#include "ir/ir.h"

#include <utility>

namespace ir {

// Number each instruction's basic block.
//
// f        : the function
// returns  : block number per line, counting from 1 top to bottom; 0 for labels
//
// in  : Main: / assign, a, 1.0, / brgt, b, d, L, / assign, d, b, / L: / return, , ,
// out : [0, 1, 1, 2, 0, 3]
vector<int> basic_blocks(const Function &f);

// Link basic blocks into a control-flow graph.
//
// f         : the function
// block_of  : basic_blocks(f)
// returns   : (from, to) block edges, without duplicates, in discovery order
//
// in  : the example above
// out : [(1, 3), (1, 2), (2, 3)]
vector<std::pair<int, int>> control_flow_graph(const Function &f, const vector<int> &block_of);

} // namespace ir
