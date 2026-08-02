# cpp_port

A C++/LLVM port of three classic compiler algorithms, wired into real LLVM
17 compiler passes and measured on real embedded benchmarks.

| Algorithm            | Paper                         | What it does                                                                                                                                                                                                |
| -------------------- | ----------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Sethi-Ullman**     | Sethi & Ullman 1970           | Reorders operands of commutative expressions so the heavier subtree evaluates first, minimizing peak register need.                                                                                         |
| **Chaitin-Briggs**   | Briggs, Cooper & Torczon 1994 | Graph-coloring register allocator with _optimistic_ coloring. A node that can't simplify isn't spilled immediately, it's given a real chance to color at select time.                                       |
| **George-Appel IRC** | George & Appel 1996           | Iterated register coalescing. Eliminates `COPY` instructions by safely merging registers, folded into the allocator above rather than run as a separate pass.                                               |
| **MWPC** (greedy)    | Zhuang & Pande 2007           | Reorders stack locals so frequently co-accessed ones sit next to each other. A greedy, polynomial approximation of the (NP-complete) adjacency problem that paper poses for differential register encoding. |

### Where register allocation actually runs

LLVM IR is always in **SSA form**: every value is defined exactly once, and
where two control-flow paths merge, a `phi` instruction picks the right
definition per predecessor. `alg-opt` and `stack-layout` are ordinary passes
over that IR. Ordinary LLVM optimization passes work
this way.

## Layout

```
opt/algorithms/   vanilla C++17, zero LLVM dependency, pluggable algorithms
opt/plugins/      thin LLVM adapters that call into opt/algorithms/
scripts/          the measurement pipeline (Python)
resources/        pipeline walkthrough, textbook referenced, and source papers
results/          per-benchmark output (report.txt, .s/.ll artifacts)
```

`opt/algorithms/` is deliberately isolated and LLVM-agnostic, where each
algorithm is understandable and testable without touching LLVM.
`opt/plugins/` only converts LLVM types into calls against that layer and
writes results back.

| Plugin (`.so`)           | Registers                              | Level                                 |
| ------------------------ | -------------------------------------- | ------------------------------------- |
| `libNPMPassesPlugin.so`  | `alg-opt`, `stack-layout`              | LLVM IR, via `opt --load-pass-plugin` |
| `libCBRegAllocPlugin.so` | `cb` allocator (`-mllvm -regalloc=cb`) | Machine IR, via `clang -Xclang -load` |

Both are ordinary shared libraries — `cmake --build` produces them, nothing
else. Neither is linked into a custom compiler; stock `clang-17`/`opt-17`
load them at compile time (`--load-pass-plugin=` for the IR-level one,
`-Xclang -load` for the allocator) and use them for exactly one invocation.
Delete the `.so` and the toolchain is back to plain unmodified LLVM.

## Build

Needs `clang-17`/`opt-17`/`cmake`/`ninja` (see `scripts/setup.sh` for a
one-time apt install on Ubuntu — this is what WSL2 and Raspberry Pi OS both
run). Windows itself never runs the compiler directly; everything below
dispatches through WSL automatically.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Produces `libNPMPassesPlugin.so` and `libCBRegAllocPlugin.so` in the repo
root.

## Run

```bash
# One benchmark, one target — target defaults to whatever this host runs
# natively (x86_64 on a laptop/WSL, armv7 on a Raspberry Pi).
python3 scripts/pipeline.py --embench crc32

# A single .c file works too
python3 scripts/pipeline.py path/to/benchmark.c

# Ablation: every optimizer on/off combination, side by side
python3 scripts/pipeline.py --embench crc32 --ablation

# All nine Embench-IoT benchmarks, ablation, written to results/<target>/
./scripts/run_ablation.sh
```

Every run compiles three variants: **baseline** (`-O0`), **custom** (our passes + allocator), and **ref** (`-O2`,
LLVM's own optimizer). Reports static assembly metrics,
IR-level before/after counts, dynamic instruction counts, and wall time. Output goes to `results/<target>/<bench>/report.txt`.
