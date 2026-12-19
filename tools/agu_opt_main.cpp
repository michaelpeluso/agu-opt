// tools/agu_opt_main.cpp
// agu-opt: runs the back-end pipeline on a program and prints each stage.
// The reader is picked by file extension: .ll is read as LLVM IR, .c is first
// compiled to LLVM IR with clang -O0, and anything else is read as CS 6291
// three-address code.
//
//   agu-opt [-G regs] [-R range] [--func name] [--no-coalesce] [--summary] file
//
//   -G n            data registers for allocation; 0 (default) keeps every variable in memory
//   -R n            free auto-modify range of the address register (default 1)
//   --func f        only this function
//   --no-coalesce   color the webs without merging copies first
//   --summary       one line per function instead of every stage

#include "ir/read_ll.h"
#include "ir/read_three_address.h"
#include "pipeline/driver.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

using std::vector;

namespace {

bool ends_with(const string &s, const string &suffix)
{
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// First clang on PATH, or $AGU_CLANG when set.
string find_clang()
{
    if (const char *env = std::getenv("AGU_CLANG")) return env;
    for (const char *c : {"clang", "clang-18", "clang-17", "clang-16", "clang-15", "clang-14"})
    {
        const string probe = string("command -v ") + c + " >/dev/null 2>&1";
        if (std::system(probe.c_str()) == 0) return c;
    }
    return "";
}

// -O0 keeps every local in a stack slot; the flag keeps source variable names.
bool compile_c(const string &path, string &ll)
{
    const string clang = find_clang();
    if (clang.empty()) { std::cerr << "agu-opt: no clang found; set AGU_CLANG\n"; return false; }

    const char *extra = std::getenv("AGU_CFLAGS");  // e.g. include paths for multi-file benchmarks
    const string cmd = clang + " -O0 -S -emit-llvm -fno-discard-value-names " + (extra ? extra : "") +
                       " -o - '" + path + "'";
    FILE *p = popen(cmd.c_str(), "r");
    if (p == nullptr) return false;

    char buf[4096];
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, p)) > 0) ll.append(buf, got);

    return pclose(p) == 0;
}

int usage()
{
    std::cerr << "usage: agu-opt [-G regs] [-R range] [--func name] [--no-coalesce] [--summary] file.(ir|ll|c)\n";
    return 2;
}

} // namespace

int main(int argc, char **argv)
{
    pipeline::Options opt;
    string path, only;
    bool summary = false;

    for (int i = 1; i < argc; ++i)
    {
        const string a = argv[i];
        if (a == "-G" && i + 1 < argc) opt.G = std::atoi(argv[++i]);
        else if (a == "-R" && i + 1 < argc) opt.R = std::atoi(argv[++i]);
        else if (a == "--func" && i + 1 < argc) only = argv[++i];
        else if (a == "--no-coalesce") opt.coalesce = false;
        else if (a == "--summary") summary = true;
        else if (!a.empty() && a[0] != '-' && path.empty()) path = a;
        else return usage();
    }
    if (path.empty() || opt.G < 0 || opt.R < 0) return usage();

    string text;
    if (ends_with(path, ".c"))
    {
        if (!compile_c(path, text)) { std::cerr << "agu-opt: clang failed on " << path << "\n"; return 1; }
    }
    else
    {
        std::ifstream in(path);
        if (!in) { std::cerr << "agu-opt: cannot read " << path << "\n"; return 1; }
        std::ostringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }

    const bool is_ll = ends_with(path, ".ll") || ends_with(path, ".c");
    const vector<ir::Function> fns = is_ll ? ir::read_ll(text) : vector<ir::Function>{ir::read_three_address(text)};

    if (summary)
    {
        std::printf("%-24s %6s %5s %9s %7s %7s %6s %6s\n", "function", "blocks", "vars", "first-use", "greedy", "optimal",
                    "copies", "merged");
    }

    for (const ir::Function &f : fns)
    {
        if (!only.empty() && f.name != only) continue;

        const pipeline::Report r = pipeline::run(f, opt);
        if (summary)
        {
            int blocks = 0;
            for (int b : r.block_of) blocks = std::max(blocks, b);
            const string best = r.optimal_cost >= 0 ? std::to_string(r.optimal_cost) : "-";
            const string merged = opt.G > 0 ? std::to_string(r.merged) : "-";  // nothing is allocated at G = 0
            std::printf("%-24s %6d %5zu %9d %7d %7s %6zu %6s\n", f.name.c_str(), blocks, r.memory_vars.size(),
                        r.first_use_cost, r.greedy_cost, best.c_str(), r.copies.size(), merged.c_str());
        }
        else
        {
            pipeline::print(f, r, opt, std::cout);
            std::cout << "\n";
        }
    }

    return 0;
}
