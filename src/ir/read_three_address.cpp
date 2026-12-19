// src/ir/read_three_address.cpp
// Reads the CS 6291 three-address format. See read_three_address.h for the
// operand roles.

#include "ir/read_three_address.h"

#include <cctype>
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

bool is_variable(const string &s)
{
    return !s.empty() && std::isalpha((unsigned char)s[0]);  // constants start with a digit or sign
}

} // namespace

Function read_three_address(const string &text, const string &name)
{
    Function f;
    f.name = name;

    std::istringstream in(text);
    string line;
    while (std::getline(in, line))
    {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        Instr ins;
        ins.text = line;

        if (line.back() == ':')
        {
            ins.is_label = true;
            ins.label = trim(line.substr(0, line.size() - 1));
            f.code.push_back(ins);
            continue;
        }

        vector<string> fields;
        std::istringstream parts(line);
        string field;
        while (std::getline(parts, field, ',')) fields.push_back(trim(field));
        while (fields.size() < 4) fields.push_back("");  // trailing commas may be dropped

        ins.op = fields[0];

        if (ins.op.compare(0, 2, "br") == 0)
        {
            for (int i = 1; i <= 2; ++i)
            {
                if (is_variable(fields[i])) ins.uses.push_back(fields[i]);
            }
            ins.targets.push_back(fields[3]);
            ins.ends_block = true;  // the not-taken path falls through to the next line
        }
        else if (ins.op == "goto")
        {
            ins.targets.push_back(fields[1]);
            ins.ends_block = true;
            ins.falls_through = false;
        }
        else if (ins.op == "return")
        {
            ins.ends_block = true;
            ins.falls_through = false;
        }
        else
        {
            if (is_variable(fields[1])) ins.defs.push_back(fields[1]);
            for (int i = 2; i <= 3; ++i)
            {
                if (is_variable(fields[i])) ins.uses.push_back(fields[i]);
            }

            const bool is_copy = ins.op == "assign" && ins.defs.size() == 1 && ins.uses.size() == 1;  // assign, d, s,
            if (is_copy) ins.copy_src = (int)f.code.size();
        }

        f.code.push_back(ins);
    }

    return f;
}

} // namespace ir
