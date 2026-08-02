"""
embench.py — Embench-IoT benchmark registry and multi-file compilation pipeline.
"""

from pathlib import Path

from utils import run, CPP_PORT_ROOT
from targets import BASE_FLAGS, REF_FLAGS, target_flags
from compile import CompileResult, apply_opt_passes, lower_to_binary

# ---------------------------------------------------------------------------
# Benchmark registry
# ---------------------------------------------------------------------------
EMBENCH_BENCHMARKS: dict[str, dict] = {
    "crc32":          {"src": "src/crc32/crc_32.c"},
    "huffbench":      {"src": "src/huffbench/libhuffbench.c"},
    "matmult-int":    {"src": "src/matmult-int/matmult-int.c"},
    "aha-mont64":     {"src": "src/aha-mont64/mont64.c"},
    "ud":             {"src": "src/ud/libud.c"},
    "edn":            {"src": "src/edn/libedn.c"},
    "sglib-combined": {"src": "src/sglib-combined/combined.c"},
    "statemate":      {"src": "src/statemate/libstatemate.c"},
    "wikisort":       {"src": "src/wikisort/libwikisort.c", "extra_link_flags": ["-lm"]},
}

EMBENCH_ROOT       = CPP_PORT_ROOT / "benchmarks" / "embench-iot"
EMBENCH_NATIVE_DIR = CPP_PORT_ROOT / "benchmarks" / "embench_native"


def embench_sources(bench_name: str) -> list[Path]:
    """Return the list of .c source files needed to compile an Embench benchmark."""
    if bench_name not in EMBENCH_BENCHMARKS:
        raise ValueError(f"Unknown Embench benchmark: {bench_name!r}. "
                         f"Known: {list(EMBENCH_BENCHMARKS)}")
    info = EMBENCH_BENCHMARKS[bench_name]
    srcs = [
        EMBENCH_ROOT / info["src"],
        EMBENCH_ROOT / "support" / "beebsc.c",
        EMBENCH_ROOT / "support" / "main.c",
        EMBENCH_NATIVE_DIR / "boardsupport.c",
    ]
    for s in srcs:
        if not s.exists():
            raise FileNotFoundError(f"Embench source not found: {s}")
    return srcs


def embench_include_flags() -> list[str]:
    return [
        "-I", str(EMBENCH_ROOT / "support"),
        "-I", str(EMBENCH_NATIVE_DIR),
        "-DHAVE_CONFIG_H",
    ]


# ---------------------------------------------------------------------------
# Compilation variants
# ---------------------------------------------------------------------------

def _compile_each_to_ll(srcs: list[Path], out_dir: Path, prefix: str,
                        clang: str, tgt: dict, iflags: list[str],
                        compile_flags: list[str]) -> list[Path]:
    """Compile each .c source to a .ll file and return the list."""
    tf = target_flags(tgt)
    ll_files = []
    for src in srcs:
        ll = out_dir / f"{prefix}_{src.stem}.ll"
        run([clang, *compile_flags, *tf, *iflags, "-emit-llvm", "-S", str(src), "-o", str(ll)])
        ll_files.append(ll)
    return ll_files


def _link_embench(bench_name: str, out_dir: Path, ll_prefix: str, linked_name: str,
                  clang: str, llvm_link: str, tgt: dict,
                  flags: list[str]) -> Path:
    """Compile every source for *bench_name* to .ll and llvm-link them into
    one linked .ll named *linked_name*.  Shared first half of all three
    Embench variants (they only differ in flags and the output name)."""
    iflags = embench_include_flags()
    srcs   = embench_sources(bench_name)
    linked = out_dir / linked_name
    ll_files = _compile_each_to_ll(srcs, out_dir, ll_prefix, clang, tgt, iflags, flags)
    run([llvm_link, "-S", *[str(f) for f in ll_files], "-o", str(linked)])
    return linked


def compile_embench_baseline(bench_name: str, out_dir: Path,
                              clang: str, llvm_link: str, tgt: dict) -> tuple[Path, Path]:
    linked   = _link_embench(bench_name, out_dir, "baseline", "baseline_linked.ll",
                             clang, llvm_link, tgt, BASE_FLAGS)
    extra_lf = EMBENCH_BENCHMARKS[bench_name].get("extra_link_flags", [])
    asm, binary = out_dir / "baseline.s", out_dir / "baseline"
    lower_to_binary(linked, asm, binary, clang, tgt, BASE_FLAGS, extra_lf)
    return asm, binary


def compile_embench_custom(bench_name: str, out_dir: Path,
                           clang: str, opt: str, llvm_link: str, tgt: dict,
                           npm_plugin: str | None = None, k: int = 14,
                           cb_plugin: str | None = None,
                           opt_exclude: frozenset = frozenset(),
                           ) -> tuple[Path, Path, Path, dict]:
    ir       = _link_embench(bench_name, out_dir, "custom", "custom.ll",
                             clang, llvm_link, tgt, BASE_FLAGS)
    extra_lf = EMBENCH_BENCHMARKS[bench_name].get("extra_link_flags", [])
    asm      = out_dir / "custom.s"
    binary   = out_dir / "custom"

    stats = apply_opt_passes(ir, opt, npm_plugin, opt_exclude=opt_exclude)
    lower_to_binary(ir, asm, binary, clang, tgt, BASE_FLAGS, extra_lf,
                    cb_plugin=cb_plugin, opt_exclude=opt_exclude, k=k)
    return ir, asm, binary, stats


def compile_embench_reference(bench_name: str, out_dir: Path,
                              clang: str, llvm_link: str, tgt: dict) -> tuple[Path, Path]:
    linked   = _link_embench(bench_name, out_dir, "ref", "ref_linked.ll",
                             clang, llvm_link, tgt, REF_FLAGS)
    extra_lf = EMBENCH_BENCHMARKS[bench_name].get("extra_link_flags", [])
    asm, binary = out_dir / "ref.s", out_dir / "ref"
    lower_to_binary(linked, asm, binary, clang, tgt, REF_FLAGS, extra_lf)
    return asm, binary


def compile_embench_all(bench_name: str, out_dir: Path,
                        clang: str, opt: str, llvm_link: str, tgt: dict,
                        npm_plugin: str | None = None, k: int = 14,
                        cb_plugin: str | None = None,
                        opt_exclude: frozenset = frozenset()) -> CompileResult:
    """Run all three Embench compile variants; return a CompileResult."""
    baseline_asm, baseline_bin = compile_embench_baseline(
        bench_name, out_dir, clang, llvm_link, tgt)
    custom_ll, custom_asm, custom_bin, stats = compile_embench_custom(
        bench_name, out_dir, clang, opt, llvm_link, tgt, npm_plugin, k,
        cb_plugin=cb_plugin, opt_exclude=opt_exclude)
    ref_asm, ref_bin = compile_embench_reference(
        bench_name, out_dir, clang, llvm_link, tgt)
    # baseline_linked.ll is the pre-pass linked IR (identical source + flags
    # to custom before our passes run), so it's the correct before/after anchor.
    return CompileResult(baseline_asm, baseline_bin, custom_ll,
                         custom_asm, custom_bin, ref_asm, ref_bin,
                         baseline_ll=out_dir / "baseline_linked.ll",
                         pass_stats=stats)
