// src/ir/ir.h
//
// ABSTRACT
//   The instruction format every front end produces and every pipeline stage
//   reads. A reader turns one input format into a Function: the CS 6291
//   three-address code (read_three_address.h) or clang -O0 LLVM IR
//   (read_ll.h). The stages after it never see which format it came from.
//
//   An instruction records only what the back end needs: which variables it
//   reads and writes, in operand order, and where control can go next.
//
//   A copy d = s marks the instruction writing d with the line that reads s.
//   In three-address code that is the same line; in -O0 LLVM IR it is the
//   load whose value the store writes back unchanged.

#pragma once

#include <string>
#include <vector>

using std::string;
using std::vector;

namespace ir {

struct Instr {
    string text;                // source line, kept for reports
    bool is_label = false;      // a label line, not an instruction
    string label;               // label name when is_label
    string op;                  // operation name, e.g. add, br, load
    vector<string> defs;        // variables written
    vector<string> uses;        // variables read, in operand order
    vector<string> targets;     // labels control may jump to
    bool ends_block = false;    // branch, goto or return
    bool falls_through = true;  // control may continue to the next line
    int copy_src = -1;          // line reading the variable copied into defs[0], -1 if not a copy
};

struct Function {
    string name;
    vector<Instr> code;
};

} // namespace ir
