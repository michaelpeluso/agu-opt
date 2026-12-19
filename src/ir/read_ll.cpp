// src/ir/read_ll.cpp
// Line-based reader for clang -O0 LLVM IR. See read_ll.h for what is kept.
// It handles the regular -O0 output clang writes, not arbitrary LLVM IR.

#include "ir/read_ll.h"

#include <cctype>
#include <map>
#include <set>
#include <sstream>

using std::vector;

namespace ir {

namespace {

string trim(const string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

bool starts_with(const string &s, const string &p)
{
    return s.compare(0, p.size(), p) == 0;
}

// Name characters LLVM allows unquoted after % or @.
bool name_char(char c)
{
    return std::isalnum((unsigned char)c) || c == '.' || c == '_' || c == '$' || c == '-';
}

string read_name(const string &s, size_t at)
{
    size_t end = at;
    while (end < s.size() && name_char(s[end])) ++end;
    return s.substr(at, end - at);
}

// Every "label %x" target on a line.
vector<string> label_targets(const string &line)
{
    vector<string> out;
    size_t at = 0;
    while ((at = line.find("label %", at)) != string::npos)
    {
        at += 7;
        out.push_back(read_name(line, at));
    }
    return out;
}

// The stack variable a pointer operand names, or "" if it is not one.
string variable_at(const string &line, size_t ptr_pos, const std::map<string, string> &slot)
{
    const auto it = slot.find(read_name(line, ptr_pos));
    return it == slot.end() ? "" : it->second;
}

} // namespace

vector<Function> read_ll(const string &text)
{
    vector<Function> fns;
    Function *fn = nullptr;
    std::map<string, string> slot;  // SSA pointer name -> stack variable it points into
    std::set<string> taken;         // variable names already used in this function
    std::set<string> element;       // SSA pointers to one element of a local array
    std::map<string, int> load_of;  // SSA value -> line of the whole-variable load that produced it

    std::istringstream in(text);
    string raw;
    while (std::getline(in, raw))
    {
        if (starts_with(raw, "define "))
        {
            fns.emplace_back();
            fn = &fns.back();
            const size_t at = raw.find('@');
            fn->name = (at == string::npos) ? "" : read_name(raw, at + 1);
            slot.clear();
            taken.clear();
            element.clear();
            load_of.clear();
            continue;
        }
        if (fn == nullptr) continue;
        if (starts_with(raw, "}")) { fn = nullptr; continue; }

        string line = raw;
        const size_t comment = line.find(';');
        if (comment != string::npos) line = line.substr(0, comment);
        line = trim(line);
        if (line.empty()) continue;

        // A switch lists its cases on the lines after it, up to "]".
        if (starts_with(line, "switch "))
        {
            string all = line;
            while (all.find(']') == string::npos && std::getline(in, raw)) all += " " + trim(raw);

            Instr ins;
            ins.text = "switch";
            ins.op = "switch";
            ins.targets = label_targets(all);
            ins.ends_block = true;
            ins.falls_through = false;
            fn->code.push_back(ins);
            continue;
        }

        if (line.back() == ':' && line.find(' ') == string::npos)
        {
            Instr ins;
            ins.is_label = true;
            ins.label = line.substr(0, line.size() - 1);
            ins.text = line;
            fn->code.push_back(ins);
            continue;
        }

        Instr ins;
        ins.text = line;

        if (line[0] == '%')
        {
            const string lhs = read_name(line, 1);
            const size_t eq = line.find(" = ");
            if (eq == string::npos) continue;
            const string rhs = line.substr(eq + 3);

            if (starts_with(rhs, "alloca "))
            {
                string var = lhs;
                const size_t addr = var.rfind(".addr");
                if (addr != string::npos && addr + 5 == var.size()) var = var.substr(0, addr);  // parameter slot
                if (std::isdigit((unsigned char)var[0])) var = "v" + var;                       // unnamed slot
                if (taken.count(var)) var = lhs;                                                // keep names unique
                taken.insert(var);
                slot[lhs] = var;
                continue;
            }

            if (starts_with(rhs, "getelementptr "))
            {
                const size_t p = rhs.find("ptr %");
                if (p == string::npos) continue;
                const string var = variable_at(rhs, p + 5, slot);
                if (var.empty()) continue;

                slot[lhs] = var;  // an element of a local array
                element.insert(lhs);
                continue;
            }

            if (starts_with(rhs, "load "))
            {
                const size_t p = rhs.find(", ptr %");
                if (p == string::npos) continue;
                const string var = variable_at(rhs, p + 7, slot);
                if (var.empty()) continue;

                // Reading one element is not a copy of the whole array.
                if (!element.count(read_name(rhs, p + 7))) load_of[lhs] = (int)fn->code.size();

                ins.op = "load";
                ins.uses.push_back(var);
                ins.text = "load " + var;
                fn->code.push_back(ins);
            }
            continue;  // every other value-producing instruction works on registers
        }

        if (starts_with(line, "store "))
        {
            const size_t p = line.rfind(", ptr %");
            if (p == string::npos) continue;
            const string var = variable_at(line, p + 7, slot);
            if (var.empty()) continue;

            // store <type> %value, ptr %dst: the value is the last token before the pointer
            const size_t space = line.rfind(' ', p - 1);
            const string value = line.substr(space + 1, p - space - 1);
            const auto loaded = (value[0] == '%') ? load_of.find(value.substr(1)) : load_of.end();

            // A loaded value written back unchanged is a copy. Writing one
            // element of an array is not a copy into the whole array.
            if (loaded != load_of.end() && !element.count(read_name(line, p + 7))) ins.copy_src = loaded->second;

            ins.op = "store";
            ins.defs.push_back(var);
            ins.text = "store " + var;
            fn->code.push_back(ins);
            continue;
        }

        if (starts_with(line, "br "))
        {
            ins.op = "br";
            ins.targets = label_targets(line);
            ins.ends_block = true;
            ins.falls_through = false;  // LLVM names both successors
            fn->code.push_back(ins);
            continue;
        }

        if (starts_with(line, "ret") || line == "unreachable")
        {
            ins.op = "return";
            ins.ends_block = true;
            ins.falls_through = false;
            fn->code.push_back(ins);
        }
    }

    return fns;
}

} // namespace ir
