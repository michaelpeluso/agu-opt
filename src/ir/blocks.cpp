// src/ir/blocks.cpp
// Leader rules and CFG construction declared in blocks.h, ported line for
// line from the author's hw3 Python.

#include "ir/blocks.h"

#include <algorithm>
#include <map>

using std::vector;

namespace ir {

vector<int> basic_blocks(const Function &f)
{
    vector<int> block_of(f.code.size(), 0);  // labels stay 0

    int count = 0;
    bool new_block = true;
    for (size_t i = 0; i < f.code.size(); ++i)
    {
        const Instr &ins = f.code[i];
        if (ins.is_label) { new_block = true; continue; }  // rule 2

        if (new_block) { ++count; new_block = false; }     // first line, or the line after rule 2 or 3
        block_of[i] = count;

        if (ins.ends_block) new_block = true;              // rule 3
    }

    return block_of;
}

vector<std::pair<int, int>> control_flow_graph(const Function &f, const vector<int> &block_of)
{
    const int n = (int)f.code.size();

    // First block at or after line i + 1. Consecutive labels all resolve to it.
    const auto next_block = [&](int i)
    {
        for (int k = i + 1; k < n; ++k)
        {
            if (block_of[k] != 0) return block_of[k];
        }
        return 0;
    };

    std::map<string, int> label_to_block;
    for (int i = 0; i < n; ++i)
    {
        if (f.code[i].is_label) label_to_block[f.code[i].label] = next_block(i);
    }

    vector<std::pair<int, int>> edges;
    const auto add_edge = [&](int from, int to)
    {
        if (to == 0) return;  // no block after the end, or an unknown label
        const std::pair<int, int> e{from, to};
        if (std::find(edges.begin(), edges.end(), e) == edges.end()) edges.push_back(e);
    };

    for (int i = 0; i < n; ++i)
    {
        const Instr &ins = f.code[i];
        if (ins.is_label) continue;

        const int b = block_of[i];
        if (ins.ends_block)
        {
            for (const string &t : ins.targets)
            {
                const auto it = label_to_block.find(t);
                if (it != label_to_block.end()) add_edge(b, it->second);
            }
            if (ins.falls_through) add_edge(b, next_block(i));  // branch not taken
        }
        else
        {
            const int nb = next_block(i);
            if (nb != b) add_edge(b, nb);  // last line of a block runs into the next one
        }
    }

    return edges;
}

} // namespace ir
