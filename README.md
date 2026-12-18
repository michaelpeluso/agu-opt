# agu-opt

An optimization pipeline for embedded processors whose address generation unit
can step for free by a bounded amount (±R). Any larger jump costs **one explicit
instruction, regardless of distance**.

Under that cost model with R = 1, offset assignment for a single address register
is **Maximum Weight Path Cover** (Liao et al. 1996). This project implements the
published algorithms by hand and checks them against exact solutions. It is in
progress and does not claim new results. See [docs/PLAN.md](docs/PLAN.md).

## Pipeline

```
C ──clang -emit-llvm──► .ll ──► 3-address IR ──► CFG / liveness
                                                      │
   algebraic reorder ──► coalescing ──► register allocation
                                                      │
              access graph ──► layout (MWPC | TSP) ──► AGU cost
```

Every stage after the front end will be implemented here, so every measured effect
is attributable to a named algorithm.

## Layout

| Path              | Contents                                                      |
| ----------------- | ------------------------------------------------------------- |
| `src/algorithms/` | Paper algorithms. Pure C++17, no I/O, independently testable.  |
| `src/ir/`         | `.ll` parsing, CFG, liveness, webs.                           |
| `src/model/`      | Machine model `M(G, A, R)` and AGU cost evaluator.            |
| `src/pipeline/`   | Stage driver.                                                 |
| `tools/`          | `agu-opt` CLI.                                                |
| `harness/`        | Benchmark compilation, parameter sweep, reporting (Python).   |
| `tests/`          | Hand-checked cases from the source papers.                    |
| `docs/`           | Plan and design notes.                                        |

## Build

No LLVM link dependency — clang is invoked as an external process to emit
`.ll`, which `src/ir/` parses itself. Any C++17 compiler works.

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
./build/bench    # measurements on synthetic inputs, about three minutes
```

## Status

| Layer | State |
| ----- | ----- |
| `src/algorithms/`: Sethi-Ullman, Briggs coloring, conservative coalescing, greedy path cover | Done, unit tested |
| `src/model/`: AGU cost model and brute-force optimal solver | Done, unit tested |
| `src/algorithms/soa_tsp`: TSP-based offset assignment | Planned |
| `src/ir/`: `.ll` parser, CFG, liveness | Planned |
| `src/pipeline/`, `agu-opt` CLI, `harness/` | Planned |

The order of work is in [docs/PLAN.md](docs/PLAN.md) §6.
