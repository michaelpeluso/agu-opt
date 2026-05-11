#pragma once
// ir/ll_parser.h — Parse a post-mem2reg LLVM IR text file into ir::Module.
//
// Usage:
//   std::string text = /* read .ll file */;
//   ir::Module mod   = ir::parse(text);
//
// The parser is intentionally narrow: it handles the subset produced by
//   clang-17 -O0 -Xclang -disable-O0-optnone -emit-llvm -S | opt -passes=mem2reg
// for integer arithmetic benchmarks.  Unrecognised instructions are stored
// verbatim as Opcode::OTHER so the module can always be round-tripped back to
// text without loss.

#include "ir.h"
#include <string>

namespace ir
{

    // Parse the full text of a .ll file.  Throws std::runtime_error on fatal
    // structural errors (e.g. unclosed function body).
    Module parse(const std::string &text);

} // namespace ir
