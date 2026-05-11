#!/usr/bin/env python3
"""
scripts/pipeline.py — cpp_port measurement pipeline.

Usage:
    python3 scripts/pipeline.py benchmarks/simple.c [--target x86_64] [--k 14] [--func compute]
    python3 scripts/pipeline.py benchmarks/simple.c --target armv7 [--k 8]

Outputs go to:  cpp_port/results/{target}/{benchmark_stem}/
    baseline.s / baseline     — clang -O0, no passes
    custom.ll / custom.s / custom — our pipeline (passes slot in here)
    ref.s / ref               — clang -O2 upper bound

Pipeline stages (TODO markers show where passes slot in):
    Stage 1  C  → LLVM IR (raw)    clang-17 -O0 [flags] -emit-llvm -S
    Stage 2  IR → IR (mem2reg)     opt-17 -passes=mem2reg   [always on]
    Stage 3  IR → IR (alg-opt)     [TODO Phase 4: ir_opt_tool --alg-opt]
    Stage 4  IR → IR (irc)         [TODO Phase 5: ir_opt_tool --irc-coalesce]
    Stage 5  IR → IR (cb-alloc)    [TODO Phase 6: ir_opt_tool --cb-alloc --k N]
    Stage 6  IR → binary           clang-17 (lowers transformed IR to native)

Architecture: LLVM IR text in → transformed LLVM IR out → clang finishes.
No LLVM dev libraries required. The table will show 0% until passes are implemented.

ARMv7 target: cross-compiles on x86_64 (requires arm-linux-gnueabihf toolchain).
              Runtime measurement skipped until --pi-host is provided.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

# ---------------------------------------------------------------------------
# Root — all outputs are anchored here regardless of cwd
# ---------------------------------------------------------------------------
CPP_PORT_ROOT = Path(__file__).resolve().parent.parent

# ---------------------------------------------------------------------------
# Target configurations
# ---------------------------------------------------------------------------
TARGETS: dict[str, dict] = {
    "x86_64": {
        "triple":      None,                        # native — no --target flag
        "extra_flags": [],
        "k_default":   14,
        "asm_arch":    "x86_64",
        "can_run":     True,                        # binary runs on build host
    },
    "armv7": {
        "triple":      "arm-linux-gnueabihf",
        "extra_flags": ["-march=armv7-a", "-mfpu=neon", "-mfloat-abi=hard"],
        "k_default":   8,
        "asm_arch":    "arm",
        "can_run":     False,                       # needs Pi; see --pi-host
    },
}

# ---------------------------------------------------------------------------
# Compilation flags (PLAN.md §9.3)
# ---------------------------------------------------------------------------
BASE_FLAGS = [
    "-O0",
    "-Xclang", "-disable-O0-optnone",
    "-fno-inline",
    "-fno-optimize-sibling-calls",
    "-fno-unroll-loops",
    "-fno-omit-frame-pointer",
]
REF_FLAGS = ["-O2"]


# ---------------------------------------------------------------------------
# Tool detection
# ---------------------------------------------------------------------------
def find_tool(names: list[str]) -> str | None:
    """Return the first name that resolves to an executable."""
    for name in names:
        result = subprocess.run(["which", name], capture_output=True, text=True)
        if result.returncode == 0:
            return name
    return None


def require_tool(names: list[str], hint: str = "") -> str:
    tool = find_tool(names)
    if tool is None:
        print(f"ERROR: none of {names} found on PATH.")
        if hint:
            print(f"  Hint: {hint}")
        sys.exit(1)
    return tool


# ---------------------------------------------------------------------------
# Subprocess helper
# ---------------------------------------------------------------------------
def run(cmd: list[str], check: bool = True, capture: bool = False) -> subprocess.CompletedProcess:
    kwargs: dict = {"check": check}
    if capture:
        kwargs.update({"capture_output": True, "text": True})
    return subprocess.run(cmd, **kwargs)


# ---------------------------------------------------------------------------
# Assembly analysis — shared
# ---------------------------------------------------------------------------
def extract_function_asm(asm_text: str, func_name: str) -> str:
    """
    Extract lines belonging to func_name.
    Handles both @function (x86 ELF) and %function (ARM ELF) markers.
    """
    lines = asm_text.splitlines()
    collecting = False
    out = []
    type_marker = re.compile(rf'\.type\s+{re.escape(func_name)}\s*,\s*[@%]function')
    size_marker = re.compile(rf'\.size\s+{re.escape(func_name)}\b')

    for line in lines:
        stripped = line.strip()
        if type_marker.search(stripped):
            collecting = True
            continue
        if collecting and size_marker.search(stripped):
            break
        if collecting:
            out.append(line)

    return "\n".join(out)


# ---------------------------------------------------------------------------
# Assembly analysis — x86-64
# ---------------------------------------------------------------------------
def analyze_asm_x86(func_asm: str) -> dict:
    """Count spills/fills/moves in x86-64 AT&T assembly."""
    total_instr  = 0
    stack_stores = 0
    stack_loads  = 0
    reg_moves    = 0

    STACK_OP = re.compile(r'-?\d+\(%r[bs]p\)')   # N(%rbp) or N(%rsp)
    REG_OP   = re.compile(r'%[re][a-zA-Z0-9]+')  # any general register
    MOV_RE   = re.compile(r'^\s*(mov[bwlq]?)\s+(.+)', re.IGNORECASE)
    PUSH_RE  = re.compile(r'^\s*push[ql]?\s+', re.IGNORECASE)
    POP_RE   = re.compile(r'^\s*pop[ql]?\s+',  re.IGNORECASE)
    SKIP_RE  = re.compile(r'^\s*($|\.|\S+:)')

    for line in func_asm.splitlines():
        if SKIP_RE.match(line):
            continue
        total_instr += 1

        if PUSH_RE.match(line):
            stack_stores += 1
            continue
        if POP_RE.match(line):
            stack_loads += 1
            continue

        m = MOV_RE.match(line)
        if not m:
            continue

        parts = [p.strip() for p in m.group(2).split(",", 1)]
        if len(parts) != 2:
            continue
        src, dst = parts

        src_stack = bool(STACK_OP.search(src))
        dst_stack = bool(STACK_OP.search(dst))
        src_reg   = bool(REG_OP.match(src))
        dst_reg   = bool(REG_OP.match(dst))

        if dst_stack and src_reg:
            stack_stores += 1
        elif src_stack and dst_reg:
            stack_loads  += 1
        elif src_reg and dst_reg:
            reg_moves    += 1

    return {"instructions": total_instr, "stack_stores": stack_stores,
            "stack_loads": stack_loads,  "reg_moves": reg_moves}


# ---------------------------------------------------------------------------
# Assembly analysis — ARMv7
# ---------------------------------------------------------------------------
def analyze_asm_arm(func_asm: str) -> dict:
    """Count spills/fills/moves in ARMv7 GNU assembly."""
    total_instr  = 0
    stack_stores = 0
    stack_loads  = 0
    reg_moves    = 0

    # Stack operand: [sp], [sp, #N], [fp], [fp, #-N]
    STACK_OP = re.compile(r'\[(sp|fp)\s*(?:,\s*#-?\d+)?\]', re.IGNORECASE)
    STR_RE   = re.compile(r'^\s*str[bh]?\s+', re.IGNORECASE)   # store → stack
    LDR_RE   = re.compile(r'^\s*ldr[bh]?\s+', re.IGNORECASE)   # load  ← stack
    PUSH_RE  = re.compile(r'^\s*push\s*\{',   re.IGNORECASE)   # callee-save push
    POP_RE   = re.compile(r'^\s*pop\s*\{',    re.IGNORECASE)   # callee-save pop
    # reg-to-reg move: "mov r0, r1"  (not "mov r0, #imm")
    MOV_RE   = re.compile(r'^\s*mov\s+(r\d+|sp|lr)\s*,\s*(r\d+|sp|lr)\b', re.IGNORECASE)
    SKIP_RE  = re.compile(r'^\s*($|\.|\S+:)')

    for line in func_asm.splitlines():
        if SKIP_RE.match(line):
            continue
        total_instr += 1

        if PUSH_RE.match(line):
            # each register in the list is one word pushed onto the stack
            regs = re.findall(r'r\d+', line, re.IGNORECASE)
            stack_stores += len(regs) if regs else 1
            continue
        if POP_RE.match(line):
            regs = re.findall(r'r\d+', line, re.IGNORECASE)
            stack_loads += len(regs) if regs else 1
            continue

        if STR_RE.match(line) and STACK_OP.search(line):
            stack_stores += 1
            continue
        if LDR_RE.match(line) and STACK_OP.search(line):
            stack_loads += 1
            continue
        if MOV_RE.match(line):
            reg_moves += 1

    return {"instructions": total_instr, "stack_stores": stack_stores,
            "stack_loads": stack_loads,  "reg_moves": reg_moves}


def analyze_asm(asm_path: Path, func_name: str, asm_arch: str) -> dict:
    text = asm_path.read_text()
    func_asm = extract_function_asm(text, func_name)
    if not func_asm.strip():
        func_asm = text   # fallback: analyse whole file
    return analyze_asm_arm(func_asm) if asm_arch == "arm" else analyze_asm_x86(func_asm)


# ---------------------------------------------------------------------------
# Runtime measurement  (x86_64 only; armv7 skips until --pi-host is wired up)
# ---------------------------------------------------------------------------
def time_binary(binary: Path, perf_bin: str | None, valgrind_bin: str | None) -> dict:
    result: dict = {"wall_s": None, "instr_count": None, "cycles": None, "source": "none"}

    # wall clock via /usr/bin/time -v
    t = subprocess.run(["/usr/bin/time", "-v", str(binary)], capture_output=True, text=True)
    for line in t.stderr.splitlines():
        if "Elapsed (wall clock)" in line:
            raw = line.split(":")[-1].strip()
            parts = raw.split(":")
            try:
                if len(parts) == 3:
                    result["wall_s"] = int(parts[0])*3600 + int(parts[1])*60 + float(parts[2])
                elif len(parts) == 2:
                    result["wall_s"] = int(parts[0])*60 + float(parts[1])
                else:
                    result["wall_s"] = float(parts[0])
            except ValueError:
                pass

    # perf first
    if perf_bin:
        p = subprocess.run([perf_bin, "stat", "-e", "instructions,cycles", str(binary)],
                           capture_output=True, text=True)
        for line in (p.stdout + p.stderr).splitlines():
            line = line.strip().replace(",", "")
            if "instructions" in line:
                m = re.search(r'(\d+)\s+instructions', line)
                if m:
                    result["instr_count"] = int(m.group(1))
                    result["source"] = "perf"
            if "cycles" in line and result["source"] == "perf":
                m = re.search(r'(\d+)\s+cycles', line)
                if m:
                    result["cycles"] = int(m.group(1))

    # valgrind fallback (WSL2: perf binary present but no HW counters)
    if result["instr_count"] is None and valgrind_bin:
        with tempfile.NamedTemporaryFile(suffix=".out", delete=False) as tf:
            vg_out = tf.name
        subprocess.run([valgrind_bin, "--tool=callgrind",
                        f"--callgrind-out-file={vg_out}", "--quiet", str(binary)],
                       capture_output=True)
        try:
            for line in Path(vg_out).read_text().splitlines():
                if line.startswith("summary:"):
                    result["instr_count"] = int(line.split()[1])
                    result["source"] = "valgrind"
                    break
        except (FileNotFoundError, ValueError, IndexError):
            pass
        os.unlink(vg_out)

    return result


# ---------------------------------------------------------------------------
# Compilation pipeline
# ---------------------------------------------------------------------------
def target_flags(cfg: dict) -> list[str]:
    """Assemble --target= and architecture flags for clang."""
    flags = []
    if cfg["triple"]:
        flags.append("--target=" + cfg["triple"])
    flags.extend(cfg["extra_flags"])
    return flags


def compile_baseline(src: Path, out_dir: Path, clang: str, tgt: dict) -> tuple[Path, Path]:
    tf = target_flags(tgt)
    asm    = out_dir / "baseline.s"
    binary = out_dir / "baseline"
    run([clang, *BASE_FLAGS, *tf, "-S", str(src), "-o", str(asm)])
    run([clang, *BASE_FLAGS, *tf, str(src), "-o", str(binary)])
    return asm, binary


def compile_custom(src: Path, out_dir: Path, clang: str, opt: str, tgt: dict,
                   ir_opt_tool: str | None = None, k: int = 14) -> tuple[Path, Path, Path]:
    tf     = target_flags(tgt)
    ir     = out_dir / "custom.ll"
    asm    = out_dir / "custom.s"
    binary = out_dir / "custom"

    # Stage 1 — C → raw LLVM IR
    run([clang, *BASE_FLAGS, *tf, "-emit-llvm", "-S", str(src), "-o", str(ir)])

    # Stage 2 — mem2reg (always; collapses alloca/load/store → clean SSA)
    run([opt, "-passes=mem2reg", str(ir), "-S", "-o", str(ir)])

    # Stage 3 — [TODO Phase 4: algebraic optimizer]
    # run([ir_opt_tool, "--alg-opt", str(ir), "-o", str(ir)])

    # Stage 4 — [TODO Phase 5: IRC coalescer]
    # run([ir_opt_tool, "--irc-coalesce", str(ir), "-o", str(ir)])

    # Stage 5 — [TODO Phase 6: Chaitin-Briggs allocator]
    # run([ir_opt_tool, "--cb-alloc", "--k", str(k), str(ir), "-o", str(ir)])

    # Stage 6 — lower IR → asm + binary (compiles the pass-through / transformed IR)
    run([clang, *BASE_FLAGS, *tf, "-S", str(ir), "-o", str(asm)])
    run([clang, *BASE_FLAGS, *tf, str(ir), "-o", str(binary)])
    return ir, asm, binary


def compile_reference(src: Path, out_dir: Path, clang: str, tgt: dict) -> tuple[Path, Path]:
    tf     = target_flags(tgt)
    asm    = out_dir / "ref.s"
    binary = out_dir / "ref"
    run([clang, *REF_FLAGS, *tf, "-S", str(src), "-o", str(asm)])
    run([clang, *REF_FLAGS, *tf, str(src), "-o", str(binary)])
    return asm, binary


# ---------------------------------------------------------------------------
# Report formatting
# ---------------------------------------------------------------------------
def fmt_int(v) -> str:
    return f"{v:,}" if v is not None else "—"

def fmt_float(v, precision=3) -> str:
    return f"{v:.{precision}f}" if v is not None else "—"

def pct_change_inv(base, custom) -> str:
    """Delta%, where negative = improvement (lower is better)."""
    if base is None or custom is None or base == 0:
        return "—"
    delta = (custom - base) / base * 100
    sign = "+" if delta > 0 else ""
    return f"{sign}{delta:.1f}%"


def print_report(bench_name: str, target: str, k: int,
                 static: dict, runtime: dict | None, out_dir: Path) -> None:
    W = 68
    COL = "{:<24} {:>12} {:>12} {:>12}  {:>10}"
    SEP = "-" * W

    print("=" * W)
    print(f"  Benchmark : {bench_name}")
    print(f"  Target    : {target}   k={k}")
    print("=" * W)

    print("\nSTATIC ASSEMBLY METRICS  (lower is better for spills/moves)")
    print(COL.format("Metric", "Baseline", "Custom", "Ref (-O2)", "Custom Δ%"))
    print(SEP)
    for label, key in [
        ("Total instructions",    "instructions"),
        ("Stack stores (spills)", "stack_stores"),
        ("Stack loads  (fills)",  "stack_loads"),
        ("Reg-reg moves",         "reg_moves"),
    ]:
        print(COL.format(label,
            fmt_int(static["baseline"].get(key)),
            fmt_int(static["custom"].get(key)),
            fmt_int(static["ref"].get(key)),
            pct_change_inv(static["baseline"].get(key), static["custom"].get(key)),
        ))

    if runtime is None:
        print(f"\nRUNTIME METRICS  — skipped (target={target})")
        if target == "armv7":
            print("  Transfer binaries to Pi and re-run with --pi-host pi@<host> (future).")
    else:
        print("\nRUNTIME METRICS  (lower is better)")
        print(COL.format("Metric", "Baseline", "Custom", "Ref (-O2)", "Custom Δ%"))
        print(SEP)
        for label, key, fmtr in [
            ("Wall time (s)",  "wall_s",      fmt_float),
            ("Dynamic instrs", "instr_count", fmt_int),
            ("CPU cycles",     "cycles",      fmt_int),
        ]:
            print(COL.format(label,
                fmtr(runtime["baseline"].get(key)),
                fmtr(runtime["custom"].get(key)),
                fmtr(runtime["ref"].get(key)),
                pct_change_inv(runtime["baseline"].get(key), runtime["custom"].get(key)),
            ))
        print(f"\n  Dynamic counts via: {runtime['custom'].get('source', 'none')}")

    print(f"\n  NOTE: Custom = Baseline until passes are implemented (expected).")
    print(f"  Artifacts : {out_dir}/")
    print("=" * W)


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------
def main() -> None:
    parser = argparse.ArgumentParser(
        description="cpp_port measurement pipeline",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("benchmark", type=Path,
                        help="Path to benchmark .c file")
    parser.add_argument("--target", choices=list(TARGETS), default="x86_64",
                        help="Target architecture (default: x86_64)")
    parser.add_argument("--k", type=int, default=None,
                        help="Register count (default: 14 for x86_64, 8 for armv7)")
    parser.add_argument("--func", type=str, default="compute",
                        help="Function to analyse in assembly (default: compute)")
    parser.add_argument("--pi-host", type=str, default=None, metavar="USER@HOST",
                        help="(future) SSH host for Pi runtime, e.g. pi@raspberrypi.local")
    args = parser.parse_args()

    tgt = TARGETS[args.target]
    k   = args.k if args.k is not None else tgt["k_default"]

    src = args.benchmark.resolve()
    if not src.exists():
        print(f"ERROR: {src} not found.")
        sys.exit(1)

    # Tool detection
    clang    = require_tool(["clang-17", "clang"], "Run scripts/setup.sh to install clang-17.")
    opt      = require_tool(["opt-17", "opt"],     "Run scripts/setup.sh to install llvm-17.")
    perf     = find_tool(["perf"])
    valgrind = find_tool(["valgrind"])
    # ir_opt_tool: prefer pre-built binary next to this script's root
    _tool_candidate = str(CPP_PORT_ROOT / "ir_opt_tool")
    ir_opt = find_tool([_tool_candidate, "ir_opt_tool"])

    can_run = tgt["can_run"]
    if args.pi_host:
        print(f"Note: --pi-host given but Pi SSH runtime not yet implemented; skipping runtime.")
        can_run = False

    print(f"Benchmark  : {src.name}")
    print(f"Target     : {args.target}   k={k}")
    print(f"Compiler   : {clang}")
    print(f"ir_opt_tool: {ir_opt or '(not found — passes disabled)'}")
    if can_run:
        dyn_tool = "perf" if perf else ("valgrind" if valgrind else "unavailable")
        print(f"Dyn counts : {dyn_tool} (perf present but WSL2 may fall back to valgrind)")
    else:
        print(f"Dyn counts : skipped ({args.target} binaries cannot run on build host)")
    print()

    # Output: results/{target}/{benchmark_stem}/
    out_dir = CPP_PORT_ROOT / "results" / args.target / src.stem
    out_dir.mkdir(parents=True, exist_ok=True)

    # --- Compile ---
    print("==> Compiling baseline...")
    baseline_asm, baseline_bin = compile_baseline(src, out_dir, clang, tgt)

    print("==> Compiling custom (our pipeline)...")
    custom_ir, custom_asm, custom_bin = compile_custom(src, out_dir, clang, opt, tgt,
                                                        ir_opt_tool=ir_opt, k=k)

    print("==> Compiling reference (-O2)...")
    ref_asm, ref_bin = compile_reference(src, out_dir, clang, tgt)

    # --- Static analysis ---
    print("==> Analysing assembly...")
    arch = tgt["asm_arch"]
    static = {
        "baseline": analyze_asm(baseline_asm, args.func, arch),
        "custom":   analyze_asm(custom_asm,   args.func, arch),
        "ref":      analyze_asm(ref_asm,       args.func, arch),
    }

    # --- Runtime measurement ---
    runtime = None
    if can_run:
        print("==> Running binaries...")
        runtime = {
            "baseline": time_binary(baseline_bin, perf, valgrind),
            "custom":   time_binary(custom_bin,   perf, valgrind),
            "ref":      time_binary(ref_bin,       perf, valgrind),
        }
    else:
        print(f"==> Skipping runtime (target={args.target}).")

    # --- Report ---
    print()
    print_report(src.name, args.target, k, static, runtime, out_dir)


if __name__ == "__main__":
    main()
