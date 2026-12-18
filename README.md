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
C ──clang -O0──► .ll ──┐
                       ├──► IR ──► basic blocks ──► CFG ──► liveness ──► webs ──► interference
course 3-address .ir ──┘                                                               │
                                                                                       ▼
   AGU cost ◄── layout (greedy path cover, brute-force check) ◄── access graph ◄── register allocation
```

Every stage after clang is implemented here, so every measured effect is
attributable to a named algorithm. Two readers feed the same IR: clang's `.ll`
for real C programs, and the three-address format used in the course. Sethi-Ullman
ordering and conservative coalescing are implemented and tested but not yet
wired into `agu-opt`.

## Layout

| Path              | Contents                                                      |
| ----------------- | ------------------------------------------------------------- |
| `src/algorithms/` | Paper algorithms. Pure C++17, no I/O, independently testable.  |
| `src/ir/`         | `.ll` and three-address readers, basic blocks, CFG, liveness, webs, interference. |
| `src/model/`      | Machine model `M(G, A, R)` and AGU cost evaluator.            |
| `src/pipeline/`   | Stage driver.                                                 |
| `tools/`          | `agu-opt` CLI.                                                |
| `examples/`       | Small inputs in both formats.                                 |
| `bench/`          | Synthetic benchmark and the real-program script.              |
| `tests/`          | Hand-checked cases from the source papers and small programs. |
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

## Usage

```
agu-opt [-G regs] [-R range] [--func name] [--summary] file.(ir|ll|c)
```

A `.c` file is compiled with `clang -O0 -S -emit-llvm` first (set `AGU_CLANG` to
pick the compiler, `AGU_CFLAGS` for include paths). `-G` is the number of data
registers. The default, 0, keeps every variable in memory. `--summary` prints one
line per function:

```
$ agu-opt --summary md5.c        # Embench md5sum
function                 blocks  vars first-use  greedy optimal
md5                          18    17        38      26       -
benchmark_body               13     7         6       3       2
```

`optimal` is `-` when a function has more than 11 variables in memory, too many
to try every layout. Without `--summary`, each stage is printed in turn, as in
the walkthrough below.

## Status

| Layer | State |
| ----- | ----- |
| `src/algorithms/`: Sethi-Ullman, Briggs coloring, conservative coalescing, greedy path cover | Done, unit tested |
| `src/model/`: AGU cost model and brute-force optimal solver | Done, unit tested |
| `src/ir/`: `.ll` and three-address readers, basic blocks, CFG, liveness, webs, interference | Done, unit tested |
| `src/pipeline/`, `agu-opt` CLI | Done, end-to-end tested |
| `src/algorithms/soa_tsp`: TSP-based offset assignment | Planned |
| Sethi-Ullman and coalescing in `agu-opt`, `harness/` parameter sweep | Planned |

The order of work is in [docs/PLAN.md](docs/PLAN.md) §6.

## How the algorithms work

Each figure walks through a small example from the source paper or the unit
tests. Every value shown was produced by running the code in `src/`.

### Offset assignment, start to finish (Liao et al.)

The example is Jünger & Mallach, Fig. 1, in [examples/jm_fig1.ir](examples/jm_fig1.ir).
Every step is printed by `agu-opt examples/jm_fig1.ir`.

```
Three-address code (course format)
  add,  c, a, b,      c = a + b
  sub,  f, g, c,      f = g - c
  sub,  c, c, e,      c = c - e
  mult, d, c, f,      d = c * f

1. Basic blocks                            ir::basic_blocks
   A leader starts each block: the first line, a label, or the line after
   a branch. No branches here, so the whole fragment is one block, B1.

2. Access sequence, per line               pipeline::run
   Sources are read, then the result is written.
   add,  c, a, b,    a b c
   sub,  f, g, c,    g c f
   sub,  c, c, e,    c e c
   mult, d, c, f,    c f d
   B1:  a b c g c f c e c c f d

3. Access graph                            mwpc::build_access_graph
   Weight = how often two variables are accessed back to back.
   c-f 3   c-g 2   c-e 2   a-b 1   b-c 1   f-d 1      (c c needs no move)

4. Greedy path cover                       mwpc::solve
   Heaviest edge first. Skip an edge that gives a variable a third
   neighbor or closes a cycle.
   c-f 3   take
   c-g 2   take
   c-e 2   skip, c already has 2 neighbors
   b-c 1   skip, c already has 2 neighbors
   f-d 1   take
   a-b 1   take
   paths a-b, g-c-f-d, e    ->    layout  a b g c f d e

5. Cost, one address register, R = 1       agu::soa_cost
   Neighbors in memory are free. Every other pair pays its weight.
   first use   a b c g f e d    pays c-f 3, c-e 2, f-d 1   =  6
   greedy      a b g c f d e    pays c-e 2, b-c 1          =  3

6. Check                                   agu::brute_force_optimal_soa
   All 7!/2 = 2520 layouts tried. The best costs 3, so greedy is optimal
   here. The greedy layout is the optimized layout printed in the paper.
```

The same function written in C ([examples/jm_fig1.c](examples/jm_fig1.c)) costs
4 for every layout: clang -O0 adds stores that copy each parameter into memory,
which changes the access sequence. Branching programs go through the same steps,
with liveness, webs, and interference computed on the control-flow graph.
[tests/test_ir.cpp](tests/test_ir.cpp) checks each of those stages on a small
branching program worked out by hand.

![Offset assignment example](docs/figures/offset_assignment.svg)

### Register allocation: optimistic coloring (Briggs, Cooper & Torczon)

Nodes are live values, edges join values that are live at the same time, and
colors are registers. Chaitin's allocator spills as soon as every remaining node
has at least k neighbors. Briggs pushes such a node anyway and only spills it if
no color is free when it is popped. In this graph with k = 3, the node Chaitin
would spill still gets a register:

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

### Real programs

`agu-opt` on the 23 C files of [Embench-IoT](https://github.com/embench/embench-iot),
compiled by clang 17 at -O0, with every variable in memory (G = 0), one address
register, and R = 1. Functions with fewer than 3 variables in memory are left out,
since every layout of them costs 0. The whole run takes 14 s, clang included.
Full output: [docs/real_programs_results.txt](docs/real_programs_results.txt).

| Functions | Layout cost: first use | Greedy | Optimal | Greedy above optimal | Greedy exactly optimal |
| --------- | ---------------------- | ------ | ------- | -------------------- | ---------------------- |
| 182, all  | 3,296                  | 2,269  |         |                      |                        |
| 161 with 11 or fewer variables | 1,175 | 707 | 664  | 6.5%                 | 122 of 161             |

Greedy cost is 31.2% below first-use layout. It is worse than first use in 3
functions (`codebook`, `sglib_rbtree_delete_if_member`, `BlockSwap`), each by 1.
The largest function has 382 variables in memory. Embench is not vendored here
(GPL-3); clone it into `benchmarks/` and run `bench/real_programs.sh` to
reproduce.

## AI disclosure

I wrote these algorithms in Python for Georgia Tech's CS 6291 Embedded Software
Optimization course (Spring 2026). I ported the ones in `src/algorithms/` and
`src/model/` to C++17 myself, with help from an AI tool. Claude (Anthropic) ported
my Python for basic blocks, the control-flow graph, liveness, webs, and
interference into `src/ir/`. Claude also wrote the `.ll` and three-address
readers, the pipeline driver, the `agu-opt` CLI, the examples, their tests, the
benchmark programs in `bench/`, the figures in `docs/figures/`, and parts of this
README. Commits that include Claude's work carry a `Co-Authored-By: Claude` line.
