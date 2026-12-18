// src/ir/liveness.h
//
// ABSTRACT
//   Liveness, webs and the interference graph over one function. Ported from
//   the author's CS 6291 hw3 Python (liveness_analysis, find_webs,
//   interference_graph).
//
//   Liveness is solved per instruction, iterating backward to a fixed point:
//
//   OUT[i] = union of IN[s] over successors s of i
//   IN[i]  = USE[i] + (OUT[i] - DEF[i])
//
//   A web joins every definition of a variable whose uses overlap, so each
//   web can live in its own register. Two webs interfere when both are live
//   on entry to, or on exit from, the same instruction.
//
//   References:
//   Aho, Lam, Sethi & Ullman, "Compilers: Principles, Techniques, and Tools" (9.2.5)

#pragma once

#include "ir/ir.h"

#include <set>
#include <utility>

namespace ir {

struct Liveness {
    vector<vector<int>> succ;          // successor lines of each line
    vector<std::set<string>> live_in;  // IN per line, empty for labels
    vector<std::set<string>> live_out; // OUT per line, empty for labels
};

struct Web {
    string name;        // variable plus a count, e.g. b2
    string var;         // the variable it belongs to
    vector<int> lines;  // lines where the web is live, ascending
};

// Solve liveness to a fixed point.
//
// f        : the function
// returns  : successors, live-in and live-out sets per line
//
// in  : assign, a, 1.0, / add, c, a, a, / return, , ,
// out : live_out = [{a}, {}, {}], live_in = [{}, {a}, {}]
Liveness liveness(const Function &f);

// Group definitions into webs.
//
// f        : the function
// lv       : liveness(f)
// returns  : webs ordered by variable of first definition, then by definition line
//
// A definition with no reachable use starts no web.
//
// in  : kProgram in tests/test_ir.cpp, a loop summing i into s, then
//       r = |s|; s = r; t = s + i
// out : i1, s1, s2, r1 (s is redefined at line 15 with no path back; t is never read)
vector<Web> webs(const Function &f, const Liveness &lv);

// Pairs of webs live at the same time.
//
// f        : the function
// lv       : liveness(f)
// ws       : webs(f, lv)
// returns  : (a, b) web-name pairs with a < b, sorted
//
// in  : kProgram in tests/test_ir.cpp
// out : (i1, r1), (i1, s1), (i1, s2)
vector<std::pair<string, string>> interference_graph(
    const Function &f,
    const Liveness &lv,
    const vector<Web> &ws
);

} // namespace ir
