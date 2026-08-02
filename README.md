# agu-opt

An optimization pipeline for embedded processors whose address generation unit
can only step by a bounded amount (±R), where the cost of a non-adjacent memory
access is **proportional to layout distance** rather than a flat one
instruction.

Under that cost model, offset assignment for a single address register is
equivalent to **Minimum Linear Arrangement**, not the Maximum Weight Path Cover
formulation the classical literature is built on. See [docs/PLAN.md](docs/PLAN.md).

## Pipeline

```
C ──clang -emit-llvm──► .ll ──► 3-address IR ──► CFG / liveness
                                                      │
   algebraic reorder ──► coalescing ──► register allocation
                                                      │
              access graph ──► layout (MWPC | MinLA) ──► AGU cost
```

Every stage after the front end is implemented here, so every measured effect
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
```

## Status

`src/algorithms/` builds. The model, IR, and pipeline layers are being brought
up in the order given by [docs/PLAN.md](docs/PLAN.md) §7 — the machine model and
arrangement solvers first, since they carry the project's central claim and can
be validated on hand-written access graphs before any IR exists.
