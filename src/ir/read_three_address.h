// src/ir/read_three_address.h
//
// ABSTRACT
//   Reads the CS 6291 three-address code into an ir::Function. One line per
//   operation, fields separated by commas, labels ending in a colon:
//
//     Main:
//     assign, a, 1.0,
//     add, c, a, d,
//     brgt, b, d, label0,
//     goto, label2, ,
//     return, , ,
//
//   Operand roles follow the course format: "op, dst, src1, src2" writes dst
//   and reads the sources; "brXX, x, y, label" reads x and y, jumps to label
//   and otherwise falls through; goto and return end their block. Operands
//   that do not start with a letter are constants and are ignored.
//   "assign, d, s," with s a variable is a copy, marked on its own line.

#pragma once

#include "ir/ir.h"

namespace ir {

// Parse three-address text into a function.
//
// text     : the program, one line per operation; blank lines and lines
//            starting with '#' are skipped
// name     : the function name to record
// returns  : one Instr per remaining line, labels included
//
// in  : "add, c, a, b,"
// out : { op: add, defs: [c], uses: [a, b] }
Function read_three_address(const string &text, const string &name = "main");

} // namespace ir
