#pragma once
// ir/ir.h — In-memory representation of a post-mem2reg LLVM IR function.
//
// Scope: only the subset emitted by `clang-17 -O0 | opt -passes=mem2reg`
// for arithmetic benchmarks.  Covering every LLVM instruction is out of scope.
//
// Supported instructions (all in SSA form after mem2reg):
//   %dst = add|sub|mul|sdiv nsw? i32|i64 %src0, %src1_or_imm
//   %dst = icmp <pred> i32|i64 %src0, %src1_or_imm
//   %dst = phi i32|i64 [ %v0, %bb0 ], [ %v1, %bb1 ], ...
//   br i1 %cond, label %true, label %false
//   br label %target
//   %dst = call i32|i64 @name(...)
//   ret i32|i64 %val | ret void
//
// Everything else (alloca, load, store, getelementptr, …) is treated as
// Opcode::OTHER and left as raw text — the passes will not touch those lines.

#include <string>
#include <vector>
#include <optional>

namespace ir
{

using std::string;
using std::vector;

    // ── Value ─────────────────────────────────────────────────────────────────
    // An SSA value: either a virtual register (%name) or an integer immediate.
    struct Value
    {
        bool is_imm;    // true → immediate; false → virtual register
        string name;    // register name without '%', or ""
        long long ival; // immediate value (valid when is_imm == true)

        static Value reg(string n) { return {false, std::move(n), 0}; }
        static Value imm(long long v) { return {true, "", v}; }

        bool operator==(const Value &o) const
        {
            if (is_imm != o.is_imm)
                return false;
            return is_imm ? (ival == o.ival) : (name == o.name);
        }
    };

    // ── Opcode ────────────────────────────────────────────────────────────────
    enum class Opcode
    {
        ADD,
        SUB,
        MUL,
        SDIV,  // binary arithmetic
        ICMP,  // integer compare
        PHI,   // phi node
        BR,    // branch (conditional or unconditional)
        CALL,  // function call
        RET,   // return
        OTHER, // anything we don't model — kept as raw text
    };

    // ── PhiIncoming ───────────────────────────────────────────────────────────
    struct PhiIncoming
    {
        Value value;
        string block; // predecessor basic-block label (without '%')
    };

    // ── Instruction ───────────────────────────────────────────────────────────
    struct Instruction
    {
        Opcode op = Opcode::OTHER;
        string dst;  // destination register name (empty if no dest)
        string type; // LLVM type string, e.g. "i64", "i32", "i1"
        string pred; // icmp predicate, e.g. "slt", "eq"

        // Operands for arithmetic / icmp / call / ret
        vector<Value> srcs;

        // Operands for phi
        vector<PhiIncoming> incoming;

        // Operands for br
        string br_cond;  // condition register (empty for unconditional)
        string br_true;  // true-branch label  (or sole target for uncond)
        string br_false; // false-branch label (empty for unconditional)

        // Arithmetic flags, e.g. "nsw", "nuw" (empty if none)
        string flags;

        // Raw text kept for OTHER and for round-trip fidelity
        string raw;
    };

    // ── BasicBlock ────────────────────────────────────────────────────────────
    struct BasicBlock
    {
        string label;     // block name (without ':'), "" for entry
        string label_raw; // original label line verbatim (with '; preds' comment)
        vector<Instruction> instrs;
    };

    // ── Function ──────────────────────────────────────────────────────────────
    struct Function
    {
        string name;                // function name (without '@')
        string ret_type;            // return type, e.g. "i64"
        vector<string> param_names; // parameter register names
        vector<string> param_types; // matching parameter types
        vector<BasicBlock> blocks;

        // Raw function signature line (for round-trip emission)
        string sig_line;

        // Lines after the closing '}' that belong to this function's metadata
        // (e.g. ".size", ".type") — stored verbatim for round-trip.
        vector<string> trailing;
    };

    // ── Module ────────────────────────────────────────────────────────────────
    // Top-level container.  Lines that aren't inside any function (module-level
    // attributes, target triples, data layouts, etc.) are stored verbatim in
    // `preamble` and `postamble` so the file round-trips exactly.
    struct Module
    {
        vector<string> preamble; // everything before the first 'define'
        vector<Function> functions;
        vector<string> postamble; // everything after the last '}'
    };

} // namespace ir
