"""
compile.py — single-file C → IR → binary compilation pipeline stages.

Public API:
    CompileResult              dataclass carrying all artifacts from one benchmark run
    compile_all(...)           run all three variants; return CompileResult
    compile_baseline/_custom/_reference(...)  individual variants (used by
                                pipeline.py's --ablation mode, which compiles
                                baseline/reference once and re-runs custom per config)
    apply_opt_passes(...)      shared by embench.py
    lower_to_binary(...)       shared by embench.py
    compile_custom_from_ir(...) shared by embench.py — the "run our passes,
                                then lower" tail end of compile_custom(),
                                factored out so multi-file (embench) callers
                                don't duplicate it.
"""

from dataclasses import dataclass, field
import re
import shutil
import sys
from pathlib import Path

from utils import run
from targets import BASE_FLAGS, REF_FLAGS, target_flags


# ---------------------------------------------------------------------------
# Result type shared across all compile paths
# ---------------------------------------------------------------------------

def _parse_stat(stderr: str, marker: str) -> int | None:
    """Extract the integer following *marker* from *stderr*."""
    idx = stderr.find(marker)
    if idx == -1:
        return None
    m = re.search(r'\d+', stderr[idx + len(marker):])
    return int(m.group()) if m else None


@dataclass
class CompileResult:
    baseline_asm: Path
    baseline_bin: Path
    custom_ll:    Path | None
    custom_asm:   Path
    custom_bin:   Path
    ref_asm:      Path
    ref_bin:      Path
    # Optional: pre-pass IR for IR-level before/after comparison.
    baseline_ll:  Path | None        = None
    # Counts reported by each optimization pass (may be empty if tool absent).
    pass_stats:   dict               = field(default_factory=dict)


# ---------------------------------------------------------------------------
# Shared building blocks
# ---------------------------------------------------------------------------

def apply_opt_passes(
    ir: Path,
    opt: str,
    npm_plugin: str | None = None,
    opt_exclude: frozenset = frozenset()
) -> dict:
    """Apply mem2reg → alg-opt → stack-layout via LLVM pass plugins.

    IR-level passes run through the LLVM New Pass Manager plugin.
    Passes listed in *opt_exclude* are skipped.  Valid exclude names:
    ``alg-opt``, ``stack-layout``, ``cb``.

    Returns a dict with pass-stat keys for use in reports.
    """
    stats: dict = {}

    run([opt, "-passes=mem2reg", str(ir), "-S", "-o", str(ir)])

    if npm_plugin:
        npm_passes = [p for p in ["alg-opt", "stack-layout"]
                      if p not in opt_exclude]
        if npm_passes:
            # check=False so opt's stderr (e.g. "invalid ELF header" from a
            # wrong-arch plugin .so) is printed before we bail out.
            r = run(
                [opt, f"--load-pass-plugin={npm_plugin}",
                 f"--passes={','.join(npm_passes)}",
                 str(ir), "-S", "-o", str(ir)],
                check=False, capture=True,
            )
            sys.stderr.write(r.stderr)
            if r.returncode:
                sys.exit(r.returncode)
            stats["alg_swapped"]     = _parse_stat(r.stderr, "swapped: ")
            stats["stack_reordered"] = _parse_stat(r.stderr, "allocas reordered")
    return stats


def lower_to_binary(ir: Path, asm: Path, binary: Path,
                    clang: str, tgt: dict,
                    compile_flags: list[str],
                    extra_link_flags: list[str] = [],
                    cb_plugin: str | None = None,
                    opt_exclude: frozenset = frozenset(),
                    k: int | None = None) -> None:
    """Lower *ir* → *asm* and *binary* using *compile_flags*.

    *cb_plugin* — path to libCBRegAllocPlugin.so.  Skipped when ``'cb'``
    is in *opt_exclude*.
    *k* — register budget forwarded to the plugin as ``-mllvm -cb-k=N``
    (the --k experiment); None leaves the target's real class size.
    """
    tf = target_flags(tgt)
    use_cb = cb_plugin and "cb" not in opt_exclude
    # The CB plugin requires at least -O1; LLVM enforces fast allocator at -O0.
    effective_flags = (
        ["-O1" if f == "-O0" else f for f in compile_flags]
        if use_cb else compile_flags
    )
    plugin_flags: list[str] = (
        ["-Xclang", "-load", "-Xclang", str(cb_plugin),
         "-mllvm", "-regalloc=cb",
         *(["-mllvm", f"-cb-k={k}"] if k is not None else [])]
        if use_cb else []
    )
    run([clang, *effective_flags, *tf, *plugin_flags, "-S", str(ir), "-o", str(asm)])
    run([clang, *effective_flags, *tf, *plugin_flags, str(ir), "-o", str(binary), *extra_link_flags])


# ---------------------------------------------------------------------------
# Single-file pipelines
# ---------------------------------------------------------------------------

def compile_baseline(src: Path, out_dir: Path, clang: str, tgt: dict) -> tuple[Path, Path]:
    tf     = target_flags(tgt)
    asm    = out_dir / "baseline.s"
    binary = out_dir / "baseline"
    run([clang, *BASE_FLAGS, *tf, "-S", str(src), "-o", str(asm)])
    run([clang, *BASE_FLAGS, *tf, str(src), "-o", str(binary)])
    return asm, binary


def compile_custom(src: Path, out_dir: Path, clang: str, opt: str, tgt: dict,
                   npm_plugin: str | None = None, k: int = 14,
                   cb_plugin: str | None = None,
                   opt_exclude: frozenset = frozenset(),
                   ) -> tuple[Path, Path, Path, Path, dict]:
    tf  = target_flags(tgt)
    ir  = out_dir / "custom.ll"
    asm = out_dir / "custom.s"
    binary  = out_dir / "custom"
    pre_ir  = out_dir / "baseline_ir.ll"  # pre-pass IR snapshot for IR metrics

    run([clang, *BASE_FLAGS, *tf, "-emit-llvm", "-S", str(src), "-o", str(ir)])
    shutil.copy(ir, pre_ir)
    stats = apply_opt_passes(ir, opt, npm_plugin, opt_exclude=opt_exclude)
    lower_to_binary(ir, asm, binary, clang, tgt, BASE_FLAGS,
                    cb_plugin=cb_plugin, opt_exclude=opt_exclude, k=k)
    return ir, asm, binary, pre_ir, stats


def compile_reference(src: Path, out_dir: Path, clang: str, tgt: dict) -> tuple[Path, Path]:
    tf     = target_flags(tgt)
    asm    = out_dir / "ref.s"
    binary = out_dir / "ref"
    run([clang, *REF_FLAGS, *tf, "-S", str(src), "-o", str(asm)])
    run([clang, *REF_FLAGS, *tf, str(src), "-o", str(binary)])
    return asm, binary


def compile_all(src: Path, out_dir: Path, clang: str, opt: str, tgt: dict,
                npm_plugin: str | None = None, k: int = 14,
                cb_plugin: str | None = None,
                opt_exclude: frozenset = frozenset()) -> CompileResult:
    """Run all three compile variants; return a CompileResult."""
    baseline_asm, baseline_bin = compile_baseline(src, out_dir, clang, tgt)
    custom_ll, custom_asm, custom_bin, pre_ir, stats = compile_custom(
        src, out_dir, clang, opt, tgt, npm_plugin, k,
        cb_plugin=cb_plugin, opt_exclude=opt_exclude)
    ref_asm, ref_bin = compile_reference(src, out_dir, clang, tgt)
    return CompileResult(baseline_asm, baseline_bin, custom_ll,
                         custom_asm, custom_bin, ref_asm, ref_bin,
                         baseline_ll=pre_ir, pass_stats=stats)
