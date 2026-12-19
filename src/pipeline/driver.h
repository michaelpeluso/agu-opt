// src/pipeline/driver.h
//
// ABSTRACT
//   Runs one function through every back-end stage in order and records what
//   each stage produced:
//
//   basic blocks -> CFG -> liveness -> webs -> interference
//     -> conservative coalescing of copy-related webs (Briggs, George tests)
//     -> register allocation (Briggs optimistic coloring, G registers)
//     -> access sequence per block, for the variables left in memory
//     -> access graph -> greedy path cover -> cost under M(G, A = 1, R)
//
//   Variables in memory are those with a spilled web, or every variable when
//   G = 0 (the classic offset assignment setting, nothing in registers). Each
//   block's access sequence reads an instruction's sources before its
//   destination, as in the author's hw4 build_access_sequence. Offset
//   assignment is per basic block, so the access graph sums the per-block
//   graphs and no edge crosses a block boundary.
//
//   A copy joins the web its destination defines to the web its source reads.
//   Coalescing runs only when G > 0, since with G = 0 nothing is allocated.
//   It merges a pair unless the webs interfere or a merge could add a spill;
//   a copy whose webs end up in one class needs no instruction.
//
//   References:
//   Liao et al., "Storage Assignment to Decrease Code Size"
//   Briggs, Cooper & Torczon, "Improvements to Graph Coloring Register Allocation"
//   George & Appel, "Iterated Register Coalescing"

#pragma once

#include "ir/ir.h"
#include "ir/liveness.h"

#include "algorithms/mwpc.h"

#include <ostream>
#include <utility>

namespace pipeline {

struct Options {
    int G = 0;              // data registers; 0 puts every variable in memory
    int R = 1;              // free auto-modify range of the address register
    int max_brute = 11;     // largest variable count to solve exactly
    bool coalesce = true;   // merge copy-related webs before coloring
};

struct Report {
    string function;
    vector<int> block_of;                          // block per line, 0 for labels
    vector<std::pair<int, int>> cfg;               // block edges
    ir::Liveness live;
    vector<ir::Web> webs;
    vector<std::pair<string, string>> interference;
    vector<std::pair<int, int>> copies;            // (dst, src) webs joined by a copy
    vector<bool> coalesced;                        // per copy, both webs share a class; empty when G = 0
    int merged = 0;                                // copies coalesced away
    vector<int> color;                             // register per web, -1 if spilled
    vector<string> memory_vars;                    // ids for offset assignment, by first access
    vector<vector<int>> sequences;                 // per block, memory variable ids
    EdgeList access_graph;
    vector<int> first_use, greedy, optimal;        // layouts; optimal empty past max_brute
    int first_use_cost = 0, greedy_cost = 0, optimal_cost = -1;
};

// Run every stage on one function.
//
// f        : the function, from either reader
// opt      : machine parameters
// returns  : each stage's result
//
// in  : examples/jm_fig1.ir, G = 0, R = 1
// out : greedy layout a b g c f d e, greedy_cost 3, optimal_cost 3, first_use_cost 6
Report run(const ir::Function &f, const Options &opt);

// Print a report one stage at a time.
void print(const ir::Function &f, const Report &r, const Options &opt, std::ostream &out);

} // namespace pipeline
