// ir/ll_writer.cpp — Emit an ir::Module back to LLVM IR text.
//
// Strategy: preserve every raw line we stored during parsing.
//
// For preamble / postamble / OTHER instructions / trailing lines:
//   we stored the original raw line → just re-emit it verbatim.
//
// For instructions we *did* parse (ADD/SUB/MUL/SDIV/ICMP/PHI/BR/CALL/RET):
//   we reconstruct the canonical LLVM IR text from the structured fields.
//   This is what allows passes to rewrite operands and have the change
//   reflected in the emitted text.
//
// The function signature line (sig_line) and block labels are also stored
// verbatim, so any attributes / alignment keywords are preserved.

#include "ll_writer.h"

#include <sstream>
#include <stdexcept>

using std::string;

namespace ir
{

    // ── Value emission ────────────────────────────────────────────────────────

    static string emit_value(const Value &v)
    {
        if (v.is_imm)
            return std::to_string(v.ival);
        return "%" + v.name;
    }

    // ── Instruction emission ──────────────────────────────────────────────────

    static string emit_instruction(const Instruction &ins)
    {
        // All unmodelled instructions are stored verbatim, with indentation.
        if (ins.op == Opcode::OTHER)
            return ins.raw.empty() ? "" : "  " + ins.raw;

        std::ostringstream out;
        // Indent instructions by two spaces (matches clang output).
        out << "  ";

        switch (ins.op)
        {
        // ── binary arithmetic ─────────────────────────────────────────────────
        case Opcode::ADD:
        case Opcode::SUB:
        case Opcode::MUL:
        case Opcode::SDIV:
        {
            const char *kw = (ins.op == Opcode::ADD)   ? "add"
                             : (ins.op == Opcode::SUB) ? "sub"
                             : (ins.op == Opcode::MUL) ? "mul"
                                                       : "sdiv";
            if (ins.srcs.size() < 2)
                throw std::runtime_error("emit: arith needs 2 srcs");
            out << "%" << ins.dst << " = " << kw;
            if (!ins.flags.empty())
                out << " " << ins.flags;
            out << " " << ins.type
                << " " << emit_value(ins.srcs[0])
                << ", " << emit_value(ins.srcs[1]);
            break;
        }

        // ── icmp ──────────────────────────────────────────────────────────────
        case Opcode::ICMP:
        {
            if (ins.srcs.size() < 2)
                throw std::runtime_error("emit: icmp needs 2 srcs");
            out << "%" << ins.dst << " = icmp " << ins.pred
                << " " << ins.type
                << " " << emit_value(ins.srcs[0])
                << ", " << emit_value(ins.srcs[1]);
            break;
        }

        // ── phi ───────────────────────────────────────────────────────────────
        case Opcode::PHI:
        {
            out << "%" << ins.dst << " = phi " << ins.type;
            for (size_t j = 0; j < ins.incoming.size(); ++j)
            {
                out << (j == 0 ? " " : ", ");
                out << "[ " << emit_value(ins.incoming[j].value)
                    << ", %" << ins.incoming[j].block << " ]";
            }
            break;
        }

        // ── br ────────────────────────────────────────────────────────────────
        case Opcode::BR:
        {
            if (ins.br_cond.empty())
            {
                // Unconditional
                out << "br label %" << ins.br_true;
            }
            else
            {
                // Conditional
                out << "br i1 %" << ins.br_cond
                    << ", label %" << ins.br_true
                    << ", label %" << ins.br_false;
            }
            break;
        }

        // ── call ──────────────────────────────────────────────────────────────
        // We never rewrite calls — always emit verbatim (with indentation).
        case Opcode::CALL:
            return ins.raw.empty() ? "" : "  " + ins.raw;

        // ── ret ───────────────────────────────────────────────────────────────
        case Opcode::RET:
        {
            if (ins.type == "void" || ins.srcs.empty())
            {
                out << "ret void";
            }
            else
            {
                out << "ret " << ins.type
                    << " " << emit_value(ins.srcs[0]);
            }
            break;
        }

        case Opcode::OTHER:
            break; // handled above
        }

        return out.str();
    }

    // ── Module emission ───────────────────────────────────────────────────────

    string emit(const Module &mod)
    {
        std::ostringstream out;

        // Preamble (target triple, data layout, global vars, …)
        for (const auto &line : mod.preamble)
            out << line << "\n";

        for (const auto &fn : mod.functions)
        {
            // Function signature line (verbatim — preserves all attributes)
            out << fn.sig_line << "\n";

            for (size_t bi = 0; bi < fn.blocks.size(); ++bi)
            {
                const BasicBlock &bb = fn.blocks[bi];

                // Block label: emit a blank separator line before each labeled
                // block (matching clang's output), then the label line verbatim.
                if (!bb.label.empty())
                {
                    out << "\n"; // blank line between blocks
                    if (!bb.label_raw.empty())
                        out << bb.label_raw << "\n"; // verbatim with '; preds' comment
                    else
                        out << bb.label << ":\n";
                }

                for (const auto &ins : bb.instrs)
                    out << emit_instruction(ins) << "\n";
            }

            // Closing brace
            out << "}\n";

            // Trailing lines attached to this function (empty in most .ll files)
            for (const auto &line : fn.trailing)
                out << line << "\n";
        }

        // Postamble (attributes, metadata, !llvm.module.flags, …)
        for (const auto &line : mod.postamble)
            out << line << "\n";

        return out.str();
    }

} // namespace ir
