// src/ir/read_ll.h
//
// ABSTRACT
//   Reads LLVM IR from clang -O0 into ir::Function, one per defined function.
//   At -O0 every local variable lives in a stack slot (an alloca) and every
//   access to it is an explicit load or store, so the access sequence falls
//   straight out of the IR (docs/PLAN.md 1.2).
//
//   Kept:    load / store of a stack variable  -> a use / a def of it
//            labels, br, switch, ret            -> blocks and control flow
//   Skipped: arithmetic, compares, calls and casts, which work on SSA
//            temporaries held in registers, and accesses through globals
//            or pointer arguments, which are not in the stack frame.
//
//   An element of a local array (getelementptr from an alloca) counts as an
//   access to the array. A parameter's slot "x.addr" is reported as "x".
//   Compile with -fno-discard-value-names to keep source variable names.
//
//   A store whose value is a load of another variable, "b = a" at -O0, is a
//   copy: the store's copy_src is the load's line. Loads and stores of one
//   array element are never copies.

#pragma once

#include "ir/ir.h"

namespace ir {

// Parse .ll text into its defined functions.
//
// text     : the module, as written by clang -S -emit-llvm
// returns  : one Function per "define", in file order
//
// in  : %c = alloca i32 / %1 = load i32, ptr %a / store i32 %3, ptr %c
// out : { op: load, uses: [a] }, { op: store, defs: [c] }
vector<Function> read_ll(const string &text);

} // namespace ir
