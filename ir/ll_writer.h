#pragma once
// ir/ll_writer.h — Emit an ir::Module back to LLVM IR text.
//
// emit(mod) produces the same text that was parsed, character-for-character,
// when no passes have modified the module.  Transformed modules produce
// valid (but different) .ll text.

#include "ir.h"
#include <string>

namespace ir
{
    // Emit the whole module to a string.
    std::string emit(const Module &mod);
}
