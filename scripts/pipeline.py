#!/usr/bin/env python3
"""
scripts/pipeline.py  —  measurement pipeline entry point.

Four stages run identically for every benchmark, regardless of input type:
    1. compile  —  baseline (-O0), custom (our passes), reference (-O2)
    2. analyze  —  static instruction counts from assembly
    3. run      —  dynamic instruction counts (perf / valgrind / remote SSH)
    4. report   —  console summary + results/{target}/{bench}/report.txt

Usage:
    python3 scripts/pipeline.py benchmarks/simple.c [--target x86_64] [--k 14]
    python3 scripts/pipeline.py --embench crc32      [--target x86_64] [--k 14]
    python3 scripts/pipeline.py --all                [--target armv7]  [--pi-host pi@192.168.1.109]

Module layout:
    utils.py        WSL dispatch, subprocess helpers, tool detection, CPP_PORT_ROOT
    targets.py      TARGETS dict, BASE_FLAGS, REF_FLAGS, target_flags()
    asm_analysis.py static instruction counters (x86-64 + ARMv7)
    runtime.py      dynamic instruction counting (perf / valgrind / remote SSH)
    compile.py      single-file C → IR → binary stages; CompileResult dataclass
    embench.py      Embench-IoT registry + multi-file compile stages
    report.py       print_report() — console + report.txt
"""

import argparse
import platform
import sys
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

from utils        import CPP_PORT_ROOT, find_tool, require_tool
from targets      import TARGETS
from asm_analysis import analyze_asm, analyze_ir_ll
from runtime      import time_binary, time_binary_remote
from compile      import (CompileResult, compile_all, compile_baseline,
                          compile_reference, compile_custom)
from embench      import (EMBENCH_BENCHMARKS, compile_embench_all,
                          compile_embench_baseline, compile_embench_reference,
                          compile_embench_custom)
from report       import print_report, print_ablation_report


# ---------------------------------------------------------------------------
# Ablation configurations
# ---------------------------------------------------------------------------
# Maps config name → frozenset of optimizer names to EXCLUDE.
# Valid exclude names: 'alg-opt', 'stack-layout', 'cb'
# (IRC coalescing has no independent toggle — it runs inside the CB plugin,
# see PLAN.md §2.3 — so excluding 'cb' also excludes IRC.)
ABLATION_CONFIGS: dict[str, frozenset] = {
    "all":        frozenset(),
    "no-alg-opt": frozenset({"alg-opt"}),
    "no-stack":   frozenset({"stack-layout"}),
    "no-cb":      frozenset({"cb"}),
    "no-npm":     frozenset({"alg-opt", "stack-layout"}),
    "none":       frozenset({"alg-opt", "stack-layout", "cb"}),
}


# ---------------------------------------------------------------------------
# Stage 1 — compile
# ---------------------------------------------------------------------------

def _compile_stage(spec: dict, out_dir: Path, tools: dict,
                   tgt: dict, k: int,
                   opt_exclude: frozenset = frozenset()) -> CompileResult:
    if spec["is_embench"]:
        return compile_embench_all(
            spec["name"], out_dir,
            clang=tools["clang"], opt=tools["opt"], llvm_link=tools["llvm_link"],
            tgt=tgt, npm_plugin=tools.get("npm_plugin"), k=k,
            cb_plugin=tools.get("cb_plugin"),
            opt_exclude=opt_exclude,
        )
    return compile_all(
        spec["src"], out_dir,
        clang=tools["clang"], opt=tools["opt"],
        tgt=tgt, npm_plugin=tools.get("npm_plugin"), k=k,
        cb_plugin=tools.get("cb_plugin"),
        opt_exclude=opt_exclude,
    )


# ---------------------------------------------------------------------------
# Stage 2 — analyze
# ---------------------------------------------------------------------------

def _analyze_stage(result: CompileResult, func_name: str, arch: str) -> dict:
    return {
        "baseline":   analyze_asm(result.baseline_asm, func_name, arch),
        "custom":     analyze_asm(result.custom_asm,   func_name, arch),
        "ref":        analyze_asm(result.ref_asm,       func_name, arch),
        # IR-level before/after: pre-pass IR vs. post-pass IR.
        "pre_ir":     analyze_ir_ll(result.baseline_ll),
        "post_ir":    analyze_ir_ll(result.custom_ll),
        "pass_stats": result.pass_stats,
    }


# ---------------------------------------------------------------------------
# Stage 3 — run
# ---------------------------------------------------------------------------

def _run_stage(result: CompileResult, bench_name: str,
               tools: dict, can_run: bool, pi_host: str | None) -> dict | None:
    if not can_run:
        return None
    if pi_host:
        return {
            "baseline": time_binary_remote(result.baseline_bin, pi_host, f"{bench_name}_baseline"),
            "custom":   time_binary_remote(result.custom_bin,   pi_host, f"{bench_name}_custom"),
            "ref":      time_binary_remote(result.ref_bin,       pi_host, f"{bench_name}_ref"),
        }
    return {
        "baseline": time_binary(result.baseline_bin, tools["perf"], tools["valgrind"]),
        "custom":   time_binary(result.custom_bin,   tools["perf"], tools["valgrind"]),
        "ref":      time_binary(result.ref_bin,       tools["perf"], tools["valgrind"]),
    }


# ---------------------------------------------------------------------------
# Orchestrator — runs all four stages for one benchmark
# ---------------------------------------------------------------------------

def _run_benchmark(spec: dict, target: str, tools: dict,
                   tgt: dict, k: int, can_run: bool, pi_host: str | None,
                   opt_exclude: frozenset = frozenset()) -> None:
    name    = spec["name"]
    out_dir = CPP_PORT_ROOT / "results" / target / name
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"[{name}] compile ...")
    result = _compile_stage(spec, out_dir, tools, tgt, k, opt_exclude=opt_exclude)

    print(f"[{name}] analyze ...")
    static = _analyze_stage(result, spec["func"], tgt["asm_arch"])

    print(f"[{name}] {'run ...' if can_run else 'run (skipped — cross-compiled) ...'}")
    runtime = _run_stage(result, name, tools, can_run, pi_host)

    print()
    print_report(spec["display"], target, k, static, runtime, out_dir)


# ---------------------------------------------------------------------------
# Ablation orchestrator — one benchmark, all optimizer configs
# ---------------------------------------------------------------------------

def _run_ablation_for_benchmark(spec: dict, target: str, tools: dict,
                                tgt: dict, k: int, can_run: bool,
                                pi_host: str | None) -> None:
    """Run every ABLATION_CONFIGS variant for one benchmark and print a
    side-by-side comparison table.  Results are saved to
    results/{target}/{bench}/ablation/ablation.txt
    """
    name     = spec["name"]
    out_dir  = CPP_PORT_ROOT / "results" / target / name
    abl_dir  = out_dir / "ablation"
    out_dir.mkdir(parents=True, exist_ok=True)
    abl_dir.mkdir(exist_ok=True)

    arch = tgt["asm_arch"]

    # ── compile baseline and reference once (shared across all configs)
    print(f"[{name}] ablation: compiling baseline + reference ...")
    if spec["is_embench"]:
        baseline_asm, baseline_bin = compile_embench_baseline(
            name, out_dir, tools["clang"], tools["llvm_link"], tgt)
        ref_asm, ref_bin = compile_embench_reference(
            name, out_dir, tools["clang"], tools["llvm_link"], tgt)
    else:
        baseline_asm, baseline_bin = compile_baseline(
            spec["src"], out_dir, tools["clang"], tgt)
        ref_asm, ref_bin = compile_reference(
            spec["src"], out_dir, tools["clang"], tgt)

    static_baseline = analyze_asm(baseline_asm, spec["func"], arch)
    static_ref      = analyze_asm(ref_asm,      spec["func"], arch)

    def _rt(binary, label):
        if not can_run:
            return None
        if pi_host:
            return time_binary_remote(binary, pi_host, label)
        return time_binary(binary, tools["perf"], tools["valgrind"])

    rt_baseline = _rt(baseline_bin, f"{name}_baseline")
    rt_ref      = _rt(ref_bin,      f"{name}_ref")

    # ── compile + measure each config
    config_results: dict = {}
    for cfg_name, opt_exclude in ABLATION_CONFIGS.items():
        print(f"[{name}] ablation: config={cfg_name} ...")
        cfg_dir = abl_dir / cfg_name
        cfg_dir.mkdir(exist_ok=True)

        if spec["is_embench"]:
            _, asm, binary, stats = compile_embench_custom(
                name, cfg_dir,
                clang=tools["clang"], opt=tools["opt"],
                llvm_link=tools["llvm_link"],
                tgt=tgt, npm_plugin=tools.get("npm_plugin"), k=k,
                cb_plugin=tools.get("cb_plugin"),
                opt_exclude=opt_exclude)
        else:
            _, asm, binary, _, stats = compile_custom(
                spec["src"], cfg_dir,
                clang=tools["clang"], opt=tools["opt"], tgt=tgt,
                npm_plugin=tools.get("npm_plugin"), k=k,
                cb_plugin=tools.get("cb_plugin"),
                opt_exclude=opt_exclude)

        config_results[cfg_name] = {
            "static":     analyze_asm(asm, spec["func"], arch),
            "runtime":    _rt(binary, f"{name}_{cfg_name}"),
            "pass_stats": stats,
        }

    print()
    print_ablation_report(
        spec["display"], target, k,
        static_baseline, static_ref,
        rt_baseline, rt_ref,
        config_results, abl_dir,
    )


# ---------------------------------------------------------------------------
# CLI helpers
# ---------------------------------------------------------------------------

def _detect_tools(_args) -> dict:
    tools = dict(
        clang     = require_tool(["clang-17", "clang"],   "Run scripts/setup.sh to install clang-17."),
        opt       = require_tool(["opt-17",   "opt"],     "Run scripts/setup.sh to install llvm-17."),
        llvm_link = find_tool(["llvm-link-17", "llvm-link"]),
        perf      = find_tool(["perf"]),
        valgrind  = find_tool(["valgrind"]),
    )
    # Auto-detect plugins built by CMake in the cpp_port root.  Warn when
    # missing: the pipeline still runs, but custom ≈ baseline (only mem2reg),
    # which is misleading on a fresh checkout / new host until rebuilt.
    npm  = CPP_PORT_ROOT / "libNPMPassesPlugin.so"
    cb   = CPP_PORT_ROOT / "libCBRegAllocPlugin.so"
    if npm.exists():
        tools["npm_plugin"] = str(npm)
    else:
        print(f"WARNING: {npm.name} not found — alg-opt/stack-layout skipped; "
              "build the plugins on this host (cmake --build build).")
    if cb.exists():
        tools["cb_plugin"] = str(cb)
    else:
        print(f"WARNING: {cb.name} not found — cb regalloc skipped; "
              "build the plugins on this host (cmake --build build).")
    return tools


def _resolve_benchmarks(args) -> list[dict]:
    """Translate CLI args into a list of benchmark spec dicts."""
    if args.all:
        return [
            {"name": n, "is_embench": True,
             "display": f"embench/{n}", "func": args.func or None}  # None → whole-file
            for n in EMBENCH_BENCHMARKS
        ]
    if args.embench:
        n = args.embench
        return [{"name": n, "is_embench": True,
                 "display": f"embench/{n}", "func": args.func or None}]
    # single .c file
    src = args.benchmark.resolve()
    if not src.exists():
        print(f"ERROR: {src} not found.")
        sys.exit(1)
    return [{"name": src.stem, "is_embench": False, "src": src,
             "display": src.name, "func": args.func or "compute"}]


# ---------------------------------------------------------------------------
# Entry point
# ---------------------------------------------------------------------------

def main() -> None:
    # Default target = whatever this host runs natively (x86_64 on
    # Windows/WSL, armv7 on a Raspberry Pi); --target overrides for
    # cross-compilation.
    host_machine = platform.machine().lower()
    default_target = next(
        (name for name, cfg in TARGETS.items() if host_machine in cfg["machines"]),
        "x86_64")

    parser = argparse.ArgumentParser(
        description="cpp_port measurement pipeline",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("benchmark", type=Path, nargs="?",
                        help="Path to a benchmark .c file")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--embench", metavar="NAME",
                       help=f"Run one Embench benchmark. Known: {', '.join(EMBENCH_BENCHMARKS)}")
    group.add_argument("--all", action="store_true",
                       help="Run all Embench benchmarks in sequence")
    parser.add_argument("--target", choices=list(TARGETS), default=default_target)
    parser.add_argument("--k", type=int, default=None,
                        help="Register count (default from target config)")
    parser.add_argument("--func", default=None,
                        help="Function name to analyse in assembly")
    parser.add_argument("--pi-host", metavar="USER@HOST",
                        help="SSH host for remote ARM execution, e.g. pi@192.168.1.109")
    parser.add_argument("--npm-plugin", metavar="PATH",
                        help="Path to libNPMPassesPlugin.so; enables the IR-level "
                             "alg-opt and stack-layout passes")
    parser.add_argument("--cb-plugin", metavar="PATH",
                        help="Path to libCBRegAllocPlugin.so; enables machine-level "
                             "Chaitin-Briggs register allocation with IRC coalescing "
                             "(clang -regalloc=cb)")
    parser.add_argument("--opt-exclude", metavar="NAMES",
                        help="Comma-separated optimizers to skip, e.g. alg-opt,cb. "
                             "Valid names: alg-opt, stack-layout, cb")
    parser.add_argument("--ablation", action="store_true",
                        help="Run all optimizer combinations and print a side-by-side "
                             "comparison table.  Results saved to "
                             "results/{target}/{bench}/ablation/ablation.txt")
    args = parser.parse_args()

    if not args.all and args.embench is None and args.benchmark is None:
        parser.error("Provide a .c file, --embench NAME, or --all")

    tgt   = TARGETS[args.target]
    k     = args.k if args.k is not None else tgt["k_default"]
    tools = _detect_tools(args)
    if args.npm_plugin:
        tools["npm_plugin"] = str(Path(args.npm_plugin).resolve())
    if args.cb_plugin:
        tools["cb_plugin"] = str(Path(args.cb_plugin).resolve())

    if (args.embench or args.all) and tools["llvm_link"] is None:
        print("ERROR: llvm-link-17 not found; required for Embench benchmarks.")
        sys.exit(1)

    # Binaries are runnable when this host's architecture matches the target
    # (Windows dispatches into x86-64 WSL; a Pi runs armv7 natively), or when
    # a remote ARM host is provided.
    can_run = host_machine in tgt["machines"] or bool(args.pi_host)
    pi_host = args.pi_host or None

    benchmarks = _resolve_benchmarks(args)

    # Parse --opt-exclude (ignored in --ablation mode, which runs all configs).
    opt_exclude: frozenset = frozenset()
    if args.opt_exclude:
        raw = {s.strip() for s in args.opt_exclude.split(",")}
        valid = {"alg-opt", "stack-layout", "cb"}
        unknown = raw - valid
        if unknown:
            parser.error(f"Unknown optimizer names in --opt-exclude: {', '.join(sorted(unknown))}. "
                         f"Valid: {', '.join(sorted(valid))}")
        opt_exclude = frozenset(raw)

    if args.all:
        print(f"Running all {len(benchmarks)} Embench benchmarks  "
              f"[target={args.target}  k={k}]\n")

    for spec in benchmarks:
        if args.ablation:
            _run_ablation_for_benchmark(spec, args.target, tools, tgt, k, can_run, pi_host)
        else:
            _run_benchmark(spec, args.target, tools, tgt, k, can_run, pi_host,
                           opt_exclude=opt_exclude)


if __name__ == "__main__":
    main()
