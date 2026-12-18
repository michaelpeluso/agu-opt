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

## How the algorithms work

Each figure walks through a small example from the source paper or the unit
tests. Every value shown was produced by running the code in `src/`.

### Offset assignment: greedy path cover (Liao et al.)

Variables that are accessed back to back should sit next to each other in
memory, so the address register can reach the next one for free. The access
graph counts how often each pair is adjacent in the access sequence. The greedy
algorithm accepts edges heaviest first, skipping any that would give a variable
a third neighbor or close a cycle. The accepted paths become the memory layout.
Example from Jünger & Mallach, Fig. 1:

![Offset assignment example](docs/figures/offset_assignment.svg)

### Register allocation: optimistic coloring (Briggs, Cooper & Torczon)

Nodes are live values, edges join values that are live at the same time, and
colors are registers. Chaitin's allocator spills as soon as every remaining node
has at least k neighbors. Briggs pushes such a node anyway and only spills it if
no color is free when it is popped. On this 4-cycle with k = 2, that avoids the
spill entirely:

![Optimistic coloring example](docs/figures/optimistic_coloring.svg)

### Coalescing: Briggs and George tests (George & Appel)

Merging the two ends of a copy removes the copy, but a merged node with too many
high-degree neighbors can force a spill. Both tests prove a merge safe without coloring
the graph. Briggs's test refuses this one. George's test accepts it, because node
1 already interferes with everything node 0 does:

![Coalescing example](docs/figures/coalescing.svg)

### Expression ordering: Sethi-Ullman labeling

Each node's label is the number of registers its subtree needs. For a commutative
operator, moving a lone leaf to the right lets it be used straight from memory
(Sethi & Ullman, Algorithm 2):

![Sethi-Ullman example](docs/figures/sethi_ullman.svg)

## Results

Measured by `./build/bench` with a fixed seed, so every run gives the same
costs. Inputs are random access sequences over n variables, of length 3n and 5n,
not real programs. Full output: [docs/bench_results.txt](docs/bench_results.txt).
Machine: Intel i7-10870H, WSL2, g++ 11.4, Release build.

**Offset assignment.** Liao's greedy path cover against the exact optimum found
by trying every layout (one address register, R = 1):

| Variables | Instances | Greedy cost above optimal | Greedy exactly optimal | Greedy time | Brute-force time |
| --------- | --------- | ------------------------- | ---------------------- | ----------- | ---------------- |
| 7         | 2,000     | 5.3%                      | 58%                    | 1.7 µs      | 0.24 ms          |
| 8         | 2,000     | 5.5%                      | 48%                    | 2.6 µs      | 1.9 ms           |
| 9         | 2,000     | 5.7%                      | 38%                    | 3.4 µs      | 17 ms            |
| 10        | 400       | 6.0%                      | 29%                    | 4.3 µs      | 182 ms           |
| 11        | 20        | 5.5%                      | 35%                    | 6.1 µs      | 2.0 s            |
| **All**   | **6,420** | **5.6%**                  | **47%**                |             |                  |

Greedy cost is 22.5% below order-of-first-use layout. On the worked example in
Jünger & Mallach Fig. 1, greedy reaches the proven optimum (cost 6 → 3). An exact
Minimum Linear Arrangement layout is worse under this cost model in 67 of 300
instances. Timings vary between runs; costs do not.

**Correctness on random inputs.** 0 violations in 18,000 checks:

- Briggs coloring: 6,000 interference graphs, no two neighbors share a register.
- Conservative coalescing: 2,000 colorable graphs, all still colorable after merging.
- Sethi-Ullman: 10,000 expression trees, each reaches the lowest possible label.

## AI disclosure

I wrote the algorithm implementations in `src/` and their unit tests in `tests/`
myself, for Georgia Tech's CS 6291 Embedded Software Optimization course
(Spring 2026). I used Claude (Anthropic) to review them. It found one bug: the
3-line fix to `flip_commutative` in `sethi_ullman.cpp` and the matching test
changes are Claude's, following Sethi & Ullman's Algorithm 2. Claude also wrote
the benchmark program in `bench/`, the figures in `docs/figures/`, and parts of
this README. Commits that include AI-written work carry a `Co-Authored-By: Claude`
line.
