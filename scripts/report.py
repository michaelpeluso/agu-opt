"""
report.py — format and save benchmark result reports.

print_report() prints to stdout and writes an identical copy to
out_dir/report.txt so every run leaves a persistent log.
"""

import io
from pathlib import Path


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


def format_report(bench_name: str, target: str, k: int,
                  static: dict, runtime: dict | None, out_dir: Path) -> str:
    """Return the full report as a string (same text printed to console)."""
    buf = io.StringIO()
    W   = 68
    COL = "{:<24} {:>12} {:>12} {:>12}  {:>10}"
    SEP = "-" * W

    buf.write("=" * W + "\n")
    buf.write(f"  Benchmark : {bench_name}\n")
    buf.write(f"  Target    : {target}   k={k}\n")
    buf.write("=" * W + "\n")

    # ------------------------------------------------------------------ passes
    ps = static.get("pass_stats", {})
    if ps:
        buf.write("\nOPTIMIZATION PASS RESULTS\n")
        if ps.get("alg_swapped") is not None:
            buf.write(f"  alg-opt      : operand pairs swapped   : {ps['alg_swapped']}\n")
        if ps.get("irc_eliminated") is not None:
            buf.write(f"  irc-coalesce : copies eliminated        : {ps['irc_eliminated']}\n")
        if ps.get("cb_eliminated") is not None:
            buf.write(f"  cb-alloc     : alloca slots eliminated  : {ps['cb_eliminated']}\n")

    # ------------------------------------------------------------------ IR
    pre  = static.get("pre_ir",  {})
    post = static.get("post_ir", {})
    if pre and post and any(v is not None for v in pre.values()):
        buf.write("\nIR-LEVEL METRICS  (pre-passes → post-passes, lower is better)\n")
        buf.write(COL.format("Metric", "Pre-Passes", "Post-Passes", "", "Delta%") + "\n")
        buf.write(SEP + "\n")
        for label, key in [
            ("Total IR instrs",    "ir_instrs"),
            ("Live alloca slots",  "ir_live_slots"),
            ("IR loads",           "ir_loads"),
            ("IR stores",          "ir_stores"),
        ]:
            buf.write(COL.format(label,
                fmt_int(pre.get(key)),
                fmt_int(post.get(key)),
                "",
                pct_change_inv(pre.get(key), post.get(key)),
            ) + "\n")

    # ------------------------------------------------------------------ asm
    buf.write("\nSTATIC ASSEMBLY METRICS  (lower is better for spills/moves)\n")
    buf.write(COL.format("Metric", "Baseline", "Custom", "Ref (-O2)", "Custom Δ%") + "\n")
    buf.write(SEP + "\n")
    for label, key in [
        ("Total instructions",    "instructions"),
        ("Stack stores (spills)", "stack_stores"),
        ("Stack loads  (fills)",  "stack_loads"),
        ("Reg-reg moves",         "reg_moves"),
    ]:
        buf.write(COL.format(label,
            fmt_int(static["baseline"].get(key)),
            fmt_int(static["custom"].get(key)),
            fmt_int(static["ref"].get(key)),
            pct_change_inv(static["baseline"].get(key), static["custom"].get(key)),
        ) + "\n")

    if runtime is None:
        buf.write(f"\nRUNTIME METRICS  — skipped (target={target})\n")
        if target == "armv7":
            buf.write("  Transfer binaries to Pi and re-run with --pi-host pi@<host> (future).\n")
    else:
        buf.write("\nRUNTIME METRICS  (lower is better)\n")
        buf.write(COL.format("Metric", "Baseline", "Custom", "Ref (-O2)", "Custom Δ%") + "\n")
        buf.write(SEP + "\n")
        for label, key, fmtr in [
            ("Wall time (s)",  "wall_s",      fmt_float),
            ("Dynamic instrs", "instr_count", fmt_int),
            ("CPU cycles",     "cycles",      fmt_int),
        ]:
            buf.write(COL.format(label,
                fmtr(runtime["baseline"].get(key)),
                fmtr(runtime["custom"].get(key)),
                fmtr(runtime["ref"].get(key)),
                pct_change_inv(runtime["baseline"].get(key), runtime["custom"].get(key)),
            ) + "\n")
        buf.write(f"\n  Dynamic counts via: {runtime['custom'].get('source', 'none')}\n")

    buf.write(f"  Artifacts : {out_dir}/\n")
    buf.write("=" * W + "\n")
    return buf.getvalue()


def print_report(bench_name: str, target: str, k: int,
                 static: dict, runtime: dict | None, out_dir: Path) -> None:
    """Print the report to stdout and save an identical copy to out_dir/report.txt."""
    text = format_report(bench_name, target, k, static, runtime, out_dir)
    print(text, end="")
    (out_dir / "report.txt").write_text(text, encoding="utf-8")


# ---------------------------------------------------------------------------
# Ablation report
# ---------------------------------------------------------------------------

# Ordered list of optimizer names and short display labels.
_OPT_KEYS   = ["alg-opt", "irc-coalesce", "stack-layout", "cb"]
_OPT_SHORT  = ["alg",     "irc",          "stk",          "cb "]

# Ordered ablation configs (same order as ABLATION_CONFIGS in pipeline.py).
_ABL_ORDER = ["all", "no-alg-opt", "no-irc", "no-stack", "no-cb", "no-npm", "none"]

# Human-readable description of each config.
_ABL_DESC = {
    "all":        "alg-opt + irc-coalesce + stack-layout + cb",
    "no-alg-opt": "irc-coalesce + stack-layout + cb  (no alg-opt)",
    "no-irc":     "alg-opt + stack-layout + cb        (no irc-coalesce)",
    "no-stack":   "alg-opt + irc-coalesce + cb         (no stack-layout)",
    "no-cb":      "alg-opt + irc-coalesce + stack-layout  (no cb)",
    "no-npm":     "cb only                             (no NPM passes)",
    "none":       "no optimizations",
}

# Which optimizers each config excludes.
_ABL_EXCLUDE = {
    "all":        frozenset(),
    "no-alg-opt": frozenset({"alg-opt"}),
    "no-irc":     frozenset({"irc-coalesce"}),
    "no-stack":   frozenset({"stack-layout"}),
    "no-cb":      frozenset({"cb"}),
    "no-npm":     frozenset({"alg-opt", "irc-coalesce", "stack-layout"}),
    "none":       frozenset({"alg-opt", "irc-coalesce", "stack-layout", "cb"}),
}


def _pick_primary(runtime: dict | None, static: dict) -> int | None:
    """Return the best available primary metric: dynamic instrs or static instrs."""
    if runtime is not None:
        v = runtime.get("instr_count")
        if v is not None:
            return v
    return static.get("instructions")


def format_ablation_report(bench_name: str, target: str, k: int,
                            static_baseline: dict,
                            static_ref: dict,
                            rt_baseline: dict | None,
                            rt_ref: dict | None,
                            config_results: dict) -> str:
    """Return ablation comparison table as a string.

    config_results : dict mapping config name → {"static": ..., "runtime": ..., "pass_stats": ...}
    """
    buf = io.StringIO()
    W   = 96

    buf.write("=" * W + "\n")
    buf.write(f"  ABLATION STUDY : {bench_name}\n")
    buf.write(f"  Target : {target}   k={k}\n")
    buf.write(f"  Key    : alg=alg-opt  irc=irc-coalesce  stk=stack-layout  cb=cb-regalloc\n")
    buf.write(f"           checkmark=enabled  x=excluded\n")
    buf.write("=" * W + "\n\n")

    # Determine primary metric label.
    use_dynamic = (rt_baseline is not None and
                   rt_baseline.get("instr_count") is not None)
    metric_label = "Dyn Instrs" if use_dynamic else "Static Instrs"

    # Reference values for delta calculations.
    base_primary = _pick_primary(rt_baseline, static_baseline)
    all_result   = config_results.get("all", {})
    all_primary  = _pick_primary(all_result.get("runtime"), all_result.get("static", {}))

    # Header row.
    HDR = "{:<14}  {:^3} {:^3} {:^3} {:^3}  {:>14}  {:>11}  {:>10}  {:>10}  {:>9}"
    SEP = "-" * W
    buf.write(HDR.format("Config", "alg", "irc", "stk", "cb",
                         metric_label, "vs Baseline", "vs All-Opts",
                         "Stk Stores", "Stk Loads") + "\n")
    buf.write(SEP + "\n")

    ROW = "{:<14}  {:^3} {:^3} {:^3} {:^3}  {:>14}  {:>11}  {:>10}  {:>10}  {:>9}"

    def _chk(cfg, opt):
        return " v " if opt not in _ABL_EXCLUDE.get(cfg, frozenset()) else " x "

    def _vs(base, val):
        if base is None or val is None or base == 0:
            return "—"
        d = (val - base) / base * 100
        return f"{'+' if d >= 0 else ''}{d:.1f}%"

    # Baseline row (no opts applied).
    buf.write(ROW.format(
        "baseline",
        " — ", " — ", " — ", " — ",
        fmt_int(base_primary),
        "—", "—",
        fmt_int(static_baseline.get("stack_stores")),
        fmt_int(static_baseline.get("stack_loads")),
    ) + "\n")

    # Config rows in defined order.
    for cfg in _ABL_ORDER:
        if cfg not in config_results:
            continue
        res     = config_results[cfg]
        primary = _pick_primary(res.get("runtime"), res.get("static", {}))
        static  = res.get("static", {})
        buf.write(ROW.format(
            cfg,
            _chk(cfg, "alg-opt"),
            _chk(cfg, "irc-coalesce"),
            _chk(cfg, "stack-layout"),
            _chk(cfg, "cb"),
            fmt_int(primary),
            _vs(base_primary, primary),
            _vs(all_primary, primary) if cfg != "all" else "—",
            fmt_int(static.get("stack_stores")),
            fmt_int(static.get("stack_loads")),
        ) + "\n")

    # Reference row (-O2).
    ref_primary = _pick_primary(rt_ref, static_ref)
    buf.write(ROW.format(
        "ref (-O2)",
        " — ", " — ", " — ", " — ",
        fmt_int(ref_primary),
        _vs(base_primary, ref_primary),
        "—",
        fmt_int(static_ref.get("stack_stores")),
        fmt_int(static_ref.get("stack_loads")),
    ) + "\n")
    buf.write(SEP + "\n")

    # Per-optimizer contribution: instrs[no-X] - instrs[all] = saved by X.
    if all_primary is not None:
        buf.write("\n  Optimizer contribution  (instrs added when that optimizer is removed):\n")
        pairs = [
            ("alg-opt",       config_results.get("no-alg-opt")),
            ("irc-coalesce",  config_results.get("no-irc")),
            ("stack-layout",  config_results.get("no-stack")),
            ("cb-regalloc",   config_results.get("no-cb")),
        ]
        for opt_label, res in pairs:
            if res is None:
                continue
            p = _pick_primary(res.get("runtime"), res.get("static", {}))
            if p is None:
                continue
            delta      = p - all_primary
            delta_pct  = (delta / all_primary * 100) if all_primary else 0
            sign       = "+" if delta >= 0 else ""
            buf.write(f"    {opt_label:<16} : {sign}{delta:>+,} instrs  "
                      f"({sign}{delta_pct:.1f}%)\n")

    buf.write("\n")
    buf.write("=" * W + "\n")
    return buf.getvalue()


def print_ablation_report(bench_name: str, target: str, k: int,
                           static_baseline: dict, static_ref: dict,
                           rt_baseline: dict | None, rt_ref: dict | None,
                           config_results: dict, abl_dir: Path) -> None:
    """Print the ablation report to stdout and save it to abl_dir/ablation.txt."""
    text = format_ablation_report(bench_name, target, k,
                                   static_baseline, static_ref,
                                   rt_baseline, rt_ref,
                                   config_results)
    print(text, end="")
    (abl_dir / "ablation.txt").write_text(text, encoding="utf-8")
