// tools/ir_opt_tool.cpp — Standalone IR optimizer.
//
// Usage:
//   ir_opt_tool [options] <input.ll> -o <output.ll>
//
// Options (all off by default; passes run in the order listed):
//   --alg-opt       Algebraic optimizer (Sethi-Ullman expression trees)  [TODO]
//   --irc-coalesce  George-Appel IRC coalescer                           [TODO]
//   --cb-alloc      Chaitin-Briggs register allocator                    [TODO]
//   -o <file>       Write output to <file>  (default: stdout)
//
// Exit codes: 0 = success, 1 = error.

#include "ir/ll_parser.h"
#include "ir/ll_writer.h"
#include "opt/alg_opt.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <cstring>

// ── helpers ──────────────────────────────────────────────────────────────────

static std::string slurp(const char *path)
{
    std::ifstream f(path);
    if (!f)
    {
        std::cerr << "ir_opt_tool: cannot open '" << path << "'\n";
        std::exit(1);
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void write_file(const char *path, const std::string &text)
{
    std::ofstream f(path);
    if (!f)
    {
        std::cerr << "ir_opt_tool: cannot write '" << path << "'\n";
        std::exit(1);
    }
    f << text;
}

// ── pass stubs ────────────────────────────────────────────────────────────────
// Each pass takes a Module by reference and modifies it in place.
// Currently all are no-ops — implementations come in later phases.

static void run_alg_opt(ir::Module &mod)
{
    int swaps = opt::alg_opt(mod);
    std::cerr << "[alg-opt] operand pairs swapped: " << swaps << "\n";
}

static void run_irc_coalesce(ir::Module & /*mod*/)
{
    // Phase 5: George-Appel IRC coalescer.
    // Will eliminate unnecessary copy instructions.
}

static void run_cb_alloc(ir::Module & /*mod*/)
{
    // Phase 6: Chaitin-Briggs register allocator.
    // Will replace virtual registers with physical registers.
}

// ── main ──────────────────────────────────────────────────────────────────────

int main(int argc, char **argv)
{
    const char *input_path = nullptr;
    const char *output_path = nullptr;
    bool do_alg_opt = false;
    bool do_irc_coalesce = false;
    bool do_cb_alloc = false;

    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--alg-opt") == 0)
            do_alg_opt = true;
        else if (std::strcmp(argv[i], "--irc-coalesce") == 0)
            do_irc_coalesce = true;
        else if (std::strcmp(argv[i], "--cb-alloc") == 0)
            do_cb_alloc = true;
        else if (std::strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            output_path = argv[++i];
        else if (argv[i][0] != '-')
            input_path = argv[i];
        else
        {
            std::cerr << "ir_opt_tool: unknown option '" << argv[i] << "'\n";
            return 1;
        }
    }

    if (!input_path)
    {
        std::cerr << "usage: ir_opt_tool [--alg-opt] [--irc-coalesce] [--cb-alloc]"
                     " <input.ll> [-o <output.ll>]\n";
        return 1;
    }

    // Parse
    ir::Module mod = ir::parse(slurp(input_path));

    // Apply passes (order matters)
    if (do_alg_opt)
        run_alg_opt(mod);
    if (do_irc_coalesce)
        run_irc_coalesce(mod);
    if (do_cb_alloc)
        run_cb_alloc(mod);

    // Emit
    std::string output = ir::emit(mod);
    if (output_path)
        write_file(output_path, output);
    else
        std::cout << output;

    return 0;
}
