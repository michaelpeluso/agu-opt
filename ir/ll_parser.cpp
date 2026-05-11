// ir/ll_parser.cpp — Parse a post-mem2reg LLVM IR .ll file.
//
// Strategy: line-oriented.  We split on '\n' and walk the lines once.
// State machine:
//   PREAMBLE   — before any 'define'; lines go to Module::preamble
//   IN_FUNC    — inside a function body; lines go to the current BasicBlock
//   POSTAMBLE  — after the last '}' of any function
//
// Instruction parsing is done in parse_instruction(), which handles our
// supported opcodes and falls back to Opcode::OTHER for everything else.

#include "ll_parser.h"

#include <sstream>
#include <stdexcept>
#include <algorithm>
#include <cctype>
#include <cstring>

using std::string;
using std::vector;

namespace ir
{

    // ── String helpers ────────────────────────────────────────────────────────

    static string trim(const string &s)
    {
        auto lo = s.find_first_not_of(" \t\r\n");
        if (lo == string::npos)
            return "";
        auto hi = s.find_last_not_of(" \t\r\n");
        return s.substr(lo, hi - lo + 1);
    }

    static bool starts_with(const string &s, const char *prefix)
    {
        return s.rfind(prefix, 0) == 0;
    }

    // ── Value parsing ─────────────────────────────────────────────────────────

    // Parse a single value token: "%name" → reg, or a decimal integer → imm.
    // `tok` should already be trimmed.
    static Value parse_value(const string &tok)
    {
        if (tok.empty())
            return Value::reg("");
        if (tok[0] == '%')
            return Value::reg(tok.substr(1));
        // Try integer immediate
        try
        {
            size_t consumed = 0;
            long long v = std::stoll(tok, &consumed);
            if (consumed == tok.size())
                return Value::imm(v); // NOLINT: method, not field
        }
        catch (...)
        {
        }
        // Fall back: treat as register name without '%' (shouldn't happen in
        // well-formed IR, but keeps parser from crashing)
        return Value::reg(tok);
    }

    // ── Function signature parsing ────────────────────────────────────────────
    //
    // Handles lines of the form:
    //   define [linkage] [ret_attrs] <type> @name([type] [attrs] %arg, ...) [fn_attrs] {
    //
    // We only need: return type, function name, parameter types and names.

    static Function parse_function_sig(const string &line)
    {
        Function fn;
        fn.sig_line = line;

        // Find '@' — everything before it after 'define' up to the last space is
        // the return type.
        auto at_pos = line.find('@');
        if (at_pos == string::npos)
            throw std::runtime_error("parse_function_sig: no '@' in: " + line);

        // Extract return type: last space-separated token before '@'
        string before_at = trim(line.substr(0, at_pos));
        {
            auto sp = before_at.rfind(' ');
            fn.ret_type = (sp == string::npos) ? before_at : before_at.substr(sp + 1);
        }

        // Extract function name: from '@' up to '('
        auto lparen = line.find('(', at_pos);
        if (lparen == string::npos)
            throw std::runtime_error("parse_function_sig: no '(' in: " + line);
        fn.name = line.substr(at_pos + 1, lparen - at_pos - 1);

        // Extract parameter list: between '(' and the matching ')'
        auto rparen = line.rfind(')');
        if (rparen == string::npos || rparen <= lparen)
            throw std::runtime_error("parse_function_sig: no ')' in: " + line);
        string params_str = line.substr(lparen + 1, rparen - lparen - 1);

        // Split parameters on ','
        if (!trim(params_str).empty())
        {
            std::stringstream ss(params_str);
            string tok;
            while (std::getline(ss, tok, ','))
            {
                tok = trim(tok);
                if (tok.empty())
                    continue;

                // Each param looks like: "i64 noundef %0" or "i64 %0" or "i64"
                // Split off the last '%...' token as the name; everything before
                // the last space-separated group is the type.
                auto pct = tok.rfind('%');
                if (pct != string::npos)
                {
                    // Name is from '%' to end
                    fn.param_names.push_back(tok.substr(pct + 1));
                    // Type is the first space-separated token
                    auto sp = tok.find(' ');
                    fn.param_types.push_back(sp != string::npos
                                                 ? tok.substr(0, sp)
                                                 : tok);
                }
                else
                {
                    // No '%' — parameter without an explicit name (declaration)
                    fn.param_types.push_back(tok);
                    fn.param_names.push_back("");
                }
            }
        }

        return fn;
    }

    // ── Instruction parsing ───────────────────────────────────────────────────

    // Parse one trimmed instruction line into an Instruction.
    // All unrecognised patterns become Opcode::OTHER with `raw` set.
    static Instruction parse_instruction(const string &line)
    {
        Instruction ins;
        ins.raw = line;

        // Helper: build an OTHER instruction
        auto other = [&]() -> Instruction
        { ins.op = Opcode::OTHER; return ins; };

        // ── br ─────────────────────────────────────────────────────────────────
        // "br i1 %cond, label %true_bb, label %false_bb"
        // "br label %target"
        if (starts_with(line, "br "))
        {
            ins.op = Opcode::BR;
            if (starts_with(line, "br label "))
            {
                // Unconditional
                auto lbl = trim(line.substr(9)); // after "br label "
                if (!lbl.empty() && lbl[0] == '%')
                    lbl = lbl.substr(1);
                ins.br_true = lbl;
            }
            else
            {
                // Conditional: "br i1 %cond, label %T, label %F"
                // Find the two 'label' keywords
                auto c1 = line.find(',');
                auto c2 = line.find(',', c1 + 1);
                if (c1 != string::npos && c2 != string::npos)
                {
                    // cond is the last token of the first segment
                    string seg0 = trim(line.substr(0, c1)); // "br i1 %cond"
                    auto sp = seg0.rfind(' ');
                    string cond_tok = (sp != string::npos)
                                          ? seg0.substr(sp + 1)
                                          : seg0;
                    if (!cond_tok.empty() && cond_tok[0] == '%')
                        cond_tok = cond_tok.substr(1);
                    ins.br_cond = cond_tok;

                    auto parse_lbl = [](string s)
                    {
                        s = trim(s);
                        // "label %name"
                        auto p = s.rfind('%');
                        if (p != string::npos)
                            return s.substr(p + 1);
                        // "label name" (numeric labels have no '%')
                        auto sp2 = s.rfind(' ');
                        return (sp2 != string::npos) ? s.substr(sp2 + 1) : s;
                    };
                    ins.br_true = parse_lbl(line.substr(c1 + 1, c2 - c1 - 1));
                    ins.br_false = parse_lbl(line.substr(c2 + 1));
                }
            }
            return ins;
        }

        // ── ret ────────────────────────────────────────────────────────────────
        // "ret void"
        // "ret i64 %val"
        // "ret i32 42"
        if (starts_with(line, "ret "))
        {
            ins.op = Opcode::RET;
            string rest = trim(line.substr(4));
            if (rest == "void")
            {
                ins.type = "void";
                return ins;
            }
            // "i64 %val" or "i32 42"
            auto sp = rest.find(' ');
            if (sp != string::npos)
            {
                ins.type = rest.substr(0, sp);
                ins.srcs.push_back(parse_value(trim(rest.substr(sp + 1))));
            }
            return ins;
        }

        // Lines below must start with "%dst = "
        auto eq_pos = line.find(" = ");
        if (eq_pos == string::npos)
            return other();

        ins.dst = trim(line.substr(0, eq_pos));
        if (!ins.dst.empty() && ins.dst[0] == '%')
            ins.dst = ins.dst.substr(1);
        string rhs = trim(line.substr(eq_pos + 3));

        // ── phi ────────────────────────────────────────────────────────────────
        // "%dst = phi i64 [ %v0, %bb0 ], [ %v1, %bb1 ], ..."
        if (starts_with(rhs, "phi "))
        {
            ins.op = Opcode::PHI;
            string rest = trim(rhs.substr(4));
            // First token is the type
            auto sp = rest.find(' ');
            ins.type = (sp != string::npos) ? rest.substr(0, sp) : rest;
            if (sp == string::npos)
                return ins;
            rest = trim(rest.substr(sp + 1));

            // Parse "[ val, %label ], [ val, %label ], ..."
            size_t pos = 0;
            while (pos < rest.size())
            {
                auto lb = rest.find('[', pos);
                if (lb == string::npos)
                    break;
                auto rb = rest.find(']', lb);
                if (rb == string::npos)
                    break;
                string pair = rest.substr(lb + 1, rb - lb - 1);
                auto comma = pair.find(',');
                if (comma != string::npos)
                {
                    PhiIncoming inc;
                    inc.value = parse_value(trim(pair.substr(0, comma)));
                    string lbl = trim(pair.substr(comma + 1));
                    if (!lbl.empty() && lbl[0] == '%')
                        lbl = lbl.substr(1);
                    inc.block = lbl;
                    ins.incoming.push_back(std::move(inc));
                }
                pos = rb + 1;
            }
            return ins;
        }

        // ── icmp ───────────────────────────────────────────────────────────────
        // "%dst = icmp slt i64 %a, %b"
        if (starts_with(rhs, "icmp "))
        {
            ins.op = Opcode::ICMP;
            string rest = trim(rhs.substr(5));
            // pred type src0, src1
            auto sp1 = rest.find(' ');
            if (sp1 == string::npos)
                return other();
            ins.pred = rest.substr(0, sp1);
            rest = trim(rest.substr(sp1 + 1));
            auto sp2 = rest.find(' ');
            if (sp2 == string::npos)
                return other();
            ins.type = rest.substr(0, sp2);
            rest = trim(rest.substr(sp2 + 1));
            auto comma = rest.find(',');
            if (comma == string::npos)
                return other();
            ins.srcs.push_back(parse_value(trim(rest.substr(0, comma))));
            ins.srcs.push_back(parse_value(trim(rest.substr(comma + 1))));
            return ins;
        }

        // ── binary arithmetic ──────────────────────────────────────────────────
        // "%dst = add nsw i64 %a, %b"
        // "%dst = mul i32 %a, 5"
        {
            static const struct
            {
                const char *kw;
                Opcode op;
            } arith[] = {
                {"add ", Opcode::ADD},
                {"sub ", Opcode::SUB},
                {"mul ", Opcode::MUL},
                {"sdiv ", Opcode::SDIV},
            };
            for (auto &entry : arith)
            {
                if (!starts_with(rhs, entry.kw))
                    continue;
                ins.op = entry.op;
                string rest = trim(rhs.substr(strlen(entry.kw)));
                // Strip optional "nsw ", "nuw ", "nuw nsw ", etc. — but remember them.
                for (const char *flag : {"nsw ", "nuw ", "nuw nsw ", "nsw nuw "})
                {
                    if (starts_with(rest, flag))
                    {
                        ins.flags = trim(string(flag));
                        rest = trim(rest.substr(strlen(flag)));
                        break;
                    }
                }
                // Now: "<type> <src0>, <src1>"
                auto sp = rest.find(' ');
                if (sp == string::npos)
                    return other();
                ins.type = rest.substr(0, sp);
                rest = trim(rest.substr(sp + 1));
                auto comma = rest.find(',');
                if (comma == string::npos)
                    return other();
                ins.srcs.push_back(parse_value(trim(rest.substr(0, comma))));
                ins.srcs.push_back(parse_value(trim(rest.substr(comma + 1))));
                return ins;
            }
        }

        // ── call ───────────────────────────────────────────────────────────────
        // "%dst = call i64 @name(...)"
        // "call void @name(...)"   ← no dst, handled separately below
        if (starts_with(rhs, "call "))
        {
            ins.op = Opcode::CALL;
            // We store these verbatim — our passes don't rewrite calls.
            return ins;
        }

        return other();
    }

    // ── Top-level call-site for no-dst instructions ───────────────────────────
    // "call void @name(...)" — no '%dst =' prefix.
    static Instruction parse_bare_instruction(const string &line)
    {
        Instruction ins;
        ins.raw = line;
        if (starts_with(line, "call "))
        {
            ins.op = Opcode::CALL;
            return ins;
        }
        ins.op = Opcode::OTHER;
        return ins;
    }

    // ── Main parser ───────────────────────────────────────────────────────────

    Module parse(const string &text)
    {
        Module mod;

        // Split into lines
        vector<string> lines;
        {
            std::stringstream ss(text);
            string l;
            while (std::getline(ss, l))
                lines.push_back(l);
        }

        enum class State
        {
            PREAMBLE,
            IN_FUNC,
            POSTAMBLE
        };
        State state = State::PREAMBLE;

        bool saw_function = false;   // once true, non-define preamble lines → postamble
        Function *cur_fn  = nullptr; // points into mod.functions.back() (inside function)
        Function *last_fn = nullptr; // points to the most recently completed function
        int depth = 0;               // brace depth inside a function

        for (size_t i = 0; i < lines.size(); ++i)
        {
            const string &raw = lines[i];
            string line = trim(raw);

            // ── POSTAMBLE ───────────────────────────────────────────────────
            if (state == State::POSTAMBLE)
            {
                if (starts_with(line, "define "))
                {
                    // Another function — fall through to PREAMBLE handler below
                    last_fn = nullptr; // inter-function lines are now all collected
                    state = State::PREAMBLE;
                }
                else
                {
                    // True module-level postamble: attributes blocks and !metadata.
                    // Inter-function lines (blank lines, "; Function Attrs:" comments)
                    // belong to the previous function's trailing, not the module postamble.
                    bool is_module_level = starts_with(line, "attributes ") ||
                                          starts_with(line, "!");
                    if (is_module_level)
                    {
                        // Once we see the first real module-level line, all
                        // subsequent lines (including blank separators) are postamble.
                        last_fn = nullptr;
                        mod.postamble.push_back(raw);
                    }
                    else if (last_fn == nullptr)
                        mod.postamble.push_back(raw);
                    else
                        last_fn->trailing.push_back(raw);
                    continue;
                }
            }

            // ── PREAMBLE ────────────────────────────────────────────────────
            if (state == State::PREAMBLE)
            {
                if (starts_with(line, "define "))
                {
                    mod.functions.push_back(parse_function_sig(line));
                    cur_fn = &mod.functions.back();
                    // Add entry block (label "")
                    cur_fn->blocks.push_back(BasicBlock{});
                    saw_function = true;
                    state = State::IN_FUNC;
                    depth = 1; // opening '{' on this line
                }
                else
                {
                    if (saw_function)
                        mod.postamble.push_back(raw);
                    else
                        mod.preamble.push_back(raw);
                }
                continue;
            }

            // ── IN_FUNC ─────────────────────────────────────────────────────
            if (state == State::IN_FUNC)
            {
                // Track brace depth
                for (char c : raw)
                {
                    if (c == '{')
                        ++depth;
                    else if (c == '}')
                        --depth;
                }

                if (depth == 0)
                {
                    // Closing '}' of this function — no look-ahead needed;
                    // inter-function lines are handled in POSTAMBLE state.
                    last_fn = cur_fn;
                    cur_fn  = nullptr;
                    state   = State::POSTAMBLE;
                    continue;
                }

                // ── Basic block label ──────────────────────────────────────
                // Labels look like: "4:" or "loop.body:" or "4:   ; preds = ..."
                // We find the first token (up to space/tab/semicolon) and check
                // that it ends with ':' and contains only valid label characters
                // (alphanumeric, '_', '.', '-').  This avoids false-positives from
                // call/store lines whose '; preds' comments contain '='.
                {
                    size_t tend = 0;
                    while (tend < line.size() && line[tend] != ' ' &&
                           line[tend] != '\t' && line[tend] != ';')
                        ++tend;
                    bool is_label = (tend > 0 && line[tend - 1] == ':');
                    if (is_label)
                    {
                        for (size_t k = 0; k + 1 < tend; ++k)
                        {
                            char c = line[k];
                            if (!std::isalnum((unsigned char)c) &&
                                c != '_' && c != '.' && c != '-')
                            {
                                is_label = false;
                                break;
                            }
                        }
                    }
                    if (is_label)
                    {
                        string lbl = line.substr(0, tend - 1);
                        BasicBlock bb;
                        bb.label     = lbl;
                        bb.label_raw = raw; // original line with comment
                        cur_fn->blocks.push_back(std::move(bb));
                        continue;
                    }
                }

                // ── Instruction ────────────────────────────────────────────
                if (!line.empty() && line[0] != '{' && line[0] != '}')
                {
                    BasicBlock &bb = cur_fn->blocks.back();
                    if (starts_with(line, "call "))
                    {
                        bb.instrs.push_back(parse_bare_instruction(line));
                    }
                    else
                    {
                        bb.instrs.push_back(parse_instruction(line));
                    }
                }
                continue;
            }
        }

        // Anything left in PREAMBLE state after all lines goes to postamble
        // (can't happen in well-formed IR, but be safe)

        return mod;
    }

} // namespace ir
