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
   AGU cost ◄── layout (greedy path cover, brute-force check) ◄── access graph ◄── coalescing + allocation
```

Every stage after clang is implemented here, so every measured effect is
attributable to a named algorithm. Two readers feed the same IR: clang's `.ll`
for real C programs, and the three-address format used in the course. Conservative
coalescing runs before register allocation.

Sethi-Ullman ordering is implemented and tested in `src/algorithms/` but is left
out of the pipeline on purpose. It orders an expression tree so that its
intermediate results, such as `a + b`, need the fewest registers. The pipeline
does not track those results: the `.ll` reader keeps only loads and stores of
variables, and register allocation colors the webs of source variables. Here
Sethi-Ullman could only change the order in which a statement loads its
variables. That would move the offset assignment cost as a side effect the
algorithm does not aim at, so a change in cost would say nothing about
Sethi-Ullman itself.
An earlier version of this project, built as LLVM plugins, did run it on 10
programs, mostly from Embench, and it swapped operands only 4 times in total.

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
agu-opt [-G regs] [-R range] [--func name] [--no-coalesce] [--summary] file.(ir|ll|c)
```

A `.c` file is compiled with `clang -O0 -S -emit-llvm` first (set `AGU_CLANG` to
pick the compiler, `AGU_CFLAGS` for include paths). `-G` is the number of data
registers. The default, 0, keeps every variable in memory. With G > 0, copies
are coalesced before coloring unless `--no-coalesce` is given. `--summary` prints
one line per function:

```
$ agu-opt --summary md5.c        # Embench md5sum
function                 blocks  vars first-use  greedy optimal copies merged
md5                          18    17        38      25       -      5      -
benchmark_body               13     7         6       2       2      0      -
```

`optimal` is `-` when a function has more than 11 variables in memory, too many
to try every layout. `copies` counts copies between two webs, and `merged` how
many coalescing removed (`-` when G = 0, since nothing is allocated). Without `--summary`, each stage is printed in turn, as in
the walkthrough below.

## Status

| Layer | State |
| ----- | ----- |
| `src/algorithms/`: Sethi-Ullman, Briggs coloring, conservative coalescing, greedy path cover | Done, unit tested |
| `src/model/`: AGU cost model and brute-force optimal solver | Done, unit tested |
| `src/ir/`: `.ll` and three-address readers, basic blocks, CFG, liveness, webs, interference | Done, unit tested |
| `src/pipeline/`, `agu-opt` CLI, coalescing before allocation | Done, end-to-end tested |
| `src/algorithms/soa_tsp`: TSP-based offset assignment | Planned |
| Parameter sweep over G, A and R | Planned |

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
   Heaviest edge first. Among equal weights, the edge with less weight
   around it goes first (Leupers & Marwedel). Skip an edge that gives a
   variable a third neighbor or closes a cycle.
   c-f 3   take
   c-g 2   take
   c-e 2   skip, c already has 2 neighbors
   a-b 1   take
   f-d 1   take
   b-c 1   skip, c already has 2 neighbors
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

`agu-opt` does not run Sethi-Ullman; [Pipeline](#pipeline) explains why.

## Results

Measured by `./build/bench` with a fixed seed, so every run gives the same
costs. Inputs are random access sequences over n variables, of length 3n and 5n,
not real programs. Full output: [docs/bench_results.txt](docs/bench_results.txt).
Machine: Intel i7-10870H, WSL2, g++ 11.4, Release build.

**Offset assignment.** Liao's greedy path cover, with Leupers & Marwedel's
tie-break, against the exact optimum found by trying every layout (one address
register, R = 1):

| Variables | Instances | Greedy cost above optimal | Greedy exactly optimal | Greedy time | Brute-force time |
| --------- | --------- | ------------------------- | ---------------------- | ----------- | ---------------- |
| 7         | 2,000     | 0.7%                      | 94%                    | 1.6 µs      | 0.22 ms          |
| 8         | 2,000     | 0.7%                      | 91%                    | 2.7 µs      | 1.9 ms           |
| 9         | 2,000     | 0.7%                      | 89%                    | 3.2 µs      | 18 ms            |
| 10        | 400       | 0.6%                      | 90%                    | 3.7 µs      | 179 ms           |
| 11        | 20        | 0.7%                      | 90%                    | 3.8 µs      | 2.0 s            |
| **All**   | **6,420** | **0.7%**                  | **91%**                |             |                  |

Greedy cost is 26.1% below order-of-first-use layout. On the worked example in
Jünger & Mallach Fig. 1, greedy reaches the proven optimum (cost 6 → 3). An exact
Minimum Linear Arrangement layout is worse under this cost model in 67 of 300
instances. Timings vary between runs; costs do not.

**Correctness on random inputs.** 0 violations in 18,000 checks:

- Briggs coloring: 6,000 interference graphs, no two neighbors share a register.
- Conservative coalescing: 2,000 colorable graphs, all still colorable after merging.
- Sethi-Ullman: 10,000 expression trees, each reaches the lowest possible label.

### Real programs

`agu-opt` on the 23 C files of [Embench-IoT](https://github.com/embench/embench-iot),
compiled by clang 17 at -O0, with one address register and R = 1. With G = 0
every variable is in memory; with G = 4 or 8 data registers, only variables with a
spilled web are. Functions with fewer than 3 variables in memory are left out,
since every layout of them costs 0. A run takes 7 to 14 s, clang included.
Full output: [docs/real_programs_results.txt](docs/real_programs_results.txt).

| G | Functions | Layout cost: first use | Greedy | Greedy lower by | Solved exactly | Greedy above optimal | Greedy exactly optimal |
| - | --------- | ---------------------- | ------ | --------------- | -------------- | -------------------- | ---------------------- |
| 0 | 182       | 3,296                  | 2,203  | 33.2%           | 161            | 0.5%                 | 158 of 161             |
| 4 | 47        | 1,064                  | 745    | 30.0%           | 40             | 0.0%                 | 40 of 40               |
| 8 | 13        | 472                    | 314    | 33.5%           | 11             | 0.5%                 | 10 of 11               |

"Solved exactly" counts the functions with 11 or fewer variables in memory, where
every layout was tried. Greedy is never worse than first use. At G = 0 it misses
the optimum in 3 functions (`_nettle_write_be32`, `ludcmp`,
`sglib__rbtree_it_compute_current_elem`), each by 1. The largest function has
382 variables in memory.

**Coalescing.** The readers find 150 copies of one whole variable into another
across Embench, each joining two different webs. Conservative coalescing merges
51 of them (34.0%) at G = 4 and 69 (46.0%) at G = 8, so those copies need no
instruction. Of the rest, 77 cannot merge at any G because both ends are live
together. The course's interference rule joins any two webs live on entry to, or
exit from, the same instruction, with no exception for the two ends of a copy.
The conservative tests refuse the others (22 at G = 4, 4 at G = 8).

Merging is not free. A merged class that spills sends all of its webs to memory,
so at G = 4 there are 354 variables in memory instead of 345 with `--no-coalesce`
(47 functions with 3 or more instead of 45). At G = 8 both runs are identical.

Embench is not vendored here (GPL-3). Clone it into `benchmarks/` and run
`bench/real_programs.sh`, with `AGU_OPTS="-G 4"` to set the registers, to
reproduce.

## AI disclosure

Basic blocks, the control-flow graph, liveness, webs, interference, graph
coloring and offset assignment started as my Python homework (hw3, hw4) for
Georgia Tech's CS 6291 Embedded Software Optimization course (Spring 2026). My
Python coloring is Chaitin's; the C++ one is Briggs's optimistic version. I wrote
Sethi-Ullman and conservative coalescing directly in C++ for an earlier LLVM
version of this project. I ported or wrote the code in `src/algorithms/` and
`src/model/` myself, with help from an AI tool.

Claude (Anthropic) ported my Python for basic blocks, the control-flow graph,
liveness, webs, and interference into `src/ir/`. Claude also wrote the `.ll`
and three-address readers, the pipeline driver (including the step that
coalesces copies before register allocation), the `agu-opt` CLI, the examples,
their tests, the benchmark programs in `bench/`, the figures in `docs/figures/`,
and parts of this README. Commits that include Claude's work carry a
`Co-Authored-By: Claude` line.
