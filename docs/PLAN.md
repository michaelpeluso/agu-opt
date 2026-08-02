# Offset Assignment for Unit-Increment AGUs

**A holistic optimization pipeline for embedded processors whose address
generation unit can only step by ±R.**

_Last updated: 2026-08-01_

---

## 0. Thesis

The classical offset-assignment literature (Liao 1995; Leupers & Marwedel 1996;
Rao & Pande 1999; Zhuang, Lau & Pande 2003) models the cost of a non-adjacent
memory access as **one** explicit address-arithmetic instruction, regardless of
how far apart the two variables sit in memory. That model assumes the hardware
provides an arbitrary-immediate address-register modify instruction
(`ADAR AR0, N` / `SBAR AR0, N`).

Many real low-end AGUs do not. They provide only auto-increment/decrement by a
small bounded step — often exactly ±1 — bundled free with the memory access.
On such a machine the cost of a non-adjacent access is **proportional to layout
distance**, not flat.

Changing that one assumption changes the problem class:

> **Claim.** For a single address register and unit-only auto-modification
> (A = 1, R = 1), offset assignment is equivalent to **Minimum Linear
> Arrangement (MinLA)**, not Maximum Weight Path Cover (MWPC).

This project builds the full optimization pipeline under that corrected cost
model, measures how much the classical MWPC-derived layouts lose on such
hardware, and imports modern MinLA heuristics that the offset-assignment
literature never considered.

---

## 1. Machine Model

The evaluation target is a parameterized abstract DSP, `M(G, A, R)`:

| Parameter | Meaning                                                              | Sweep values     |
| --------- | -------------------------------------------------------------------- | ---------------- |
| `G`       | general-purpose registers available to the allocator                  | 4, 8, 16         |
| `A`       | address registers driving the AGU                                     | 1, 2, 4, 8       |
| `R`       | auto-modify range: AR may change by δ ∈ [−R, +R]                     | 1, 2, 4, ∞       |

**Cost rules.**

1. Every load/store bundles **one free** address-register modification of
   magnitude ≤ `R`.
2. Any further movement requires explicit modify instructions, each also
   limited to ±`R`. There is no arbitrary-immediate modify.
3. `R = ∞` recovers the classical model (any distance reachable in one
   explicit instruction) and exists purely as the comparison baseline.

**Cost function.** For a layout `pos: vars → {0..n−1}` and access graph edge
`(u,v)` with weight `w` (number of times `u` and `v` are accessed
consecutively), let `d = |pos(u) − pos(v)|`. Then

```
cost(u,v) = w · max(0, ceil(d / R) − 1)
SOA_cost  = Σ over all edges
```

At `R = ∞` this collapses to `w · [d > 1]`, i.e. the classical "flat 1 per
uncovered edge" — confirming the model is a strict generalization.

---

## 2. The Core Result

**At `R = 1`:** `cost(u,v) = w · (d − 1)`, so

```
SOA_cost = Σ w·d  −  Σ w  =  MinLA(layout) − W
```

`W` is the total access-graph edge weight, a constant independent of layout.
Minimizing SOA cost is therefore **exactly** minimizing `Σ w·d` — the Minimum
Linear Arrangement objective.

**Why this matters:**

- MWPC only rewards making heavy edges *adjacent*; it is indifferent to how far
  apart the endpoints of an uncovered edge end up. MinLA penalizes every edge
  in proportion to its stretch. Layouts optimal under one are routinely
  non-optimal under the other.
- MinLA is a well-studied problem with a modern heuristic literature (spectral
  / Fiedler-vector sequencing, multilevel coarsen-refine, simulated annealing)
  that the offset-assignment line of work — which effectively stopped around
  2012 — never drew on.
- For `A > 1` the problem becomes *partition the access graph into `A` parts,
  then solve MinLA within each part* — a graph-partitioning + arrangement
  problem, again with modern tooling available.

**To verify before committing to the write-up** (§10): the equivalence is
straightforward algebra, but the claim that no prior work states it needs a
literature check against Sudarsanam, Liao & Devadas (DAC'97), which studies
address arithmetic with a `−l..+l` auto-increment range and is the closest
existing treatment.

---

## 3. Pipeline

Every stage is ours; nothing is delegated to a black box, so every effect is
attributable to a named algorithm.

```
C source
   │  clang -O1 -emit-llvm -S          (external front end: realistic input only)
   ▼
.ll text
   │  src/ir/parse_ll                  → linear 3-address IR
   ▼
IR ──► basic blocks ──► CFG ──► liveness / webs         src/ir/
   │
   ├─ 1. Algebraic reorder (Sethi-Ullman + LCAS)        changes access SEQUENCE
   ├─ 2. Coalescing (Briggs / George tests)             changes access GRAPH
   ├─ 3. Register allocation (Chaitin-Briggs)           decides what LIVES IN MEMORY
   ├─ 4. Access-sequence construction                   → weighted access graph
   ├─ 5. Layout: MWPC (classical) | MinLA (ours)        → variable offsets
   └─ 6. AGU assignment + cost evaluation               src/model/
   ▼
Cost report under M(G, A, R)
```

The intellectual hook is the **coupling between stages 1–3 and stage 5**:
algebraic reordering rewrites the access sequence, coalescing merges access-graph
nodes, and allocation determines which values are memory-resident at all. All
three change the MinLA instance that stage 5 must solve. Decisions made to
minimize register pressure are not the decisions that minimize AGU cost.

---

## 4. Repository Layout

```
src/
  algorithms/     pure C++17, no I/O, no IR dependency — independently testable
    sethi_ullman.{h,cpp}     Sethi & Ullman 1970
    cb_coloring.{h,cpp}      Briggs, Cooper & Torczon 1994
    irc_coalesce.{h,cpp}     George & Appel 1996
    mwpc.{h,cpp}             Liao 1995 greedy path cover  (classical baseline)
    minla.{h,cpp}            NEW — linear-arrangement solvers (§5)
  ir/             .ll text -> 3-address IR, CFG, liveness, webs
  model/          machine model M(G,A,R) + AGU cost evaluator
  pipeline/       stage driver
tools/            agu-opt CLI entry point
harness/          Python: benchmark compile, parameter sweep, reporting
tests/            hand-checked cases from the source papers
benchmarks/       DSP kernels + embedded suite sources
docs/             this plan
papers/           reference material (not tracked)
results/          measurement output (not tracked)
```

**Invariant:** `src/algorithms/` never includes anything from `src/ir/` or
`src/model/`. It stays a library of paper algorithms that a unit test can
exercise on hand-built graphs.

---

## 5. Algorithm Inventory

### Classical (baselines — implemented)

| Algorithm            | Source                        | Role in pipeline                   |
| -------------------- | ----------------------------- | ---------------------------------- |
| Sethi-Ullman labeling | Sethi & Ullman 1970          | Stage 1 — operand reorder          |
| Chaitin-Briggs        | Briggs, Cooper & Torczon 1994 | Stage 3 — optimistic coloring      |
| George-Appel IRC      | George & Appel 1996           | Stage 2 — conservative coalescing  |
| Greedy MWPC           | Liao 1995                     | Stage 5 — **classical baseline**   |

### Modern additions (to implement)

| Algorithm                      | Why                                                        |
| ------------------------------ | ---------------------------------------------------------- |
| **Spectral sequencing**        | Order by Fiedler vector of the access-graph Laplacian. Standard MinLA heuristic; O(n·iters) via power iteration. Cheap, strong, and gives the write-up a non-1990s method. |
| **Multilevel refine**          | Coarsen the access graph, arrange, uncoarsen with local swaps. The workhorse of modern graph-layout tooling. |
| **AGU-aware coalescing tiebreak** | Among conservatively-safe (Briggs/George-passing) merges, prefer the one minimizing predicted MinLA stretch. This is the stage-2/stage-5 coupling made explicit. |

### Explicitly out of scope

Floating-point register classes, rematerialization, array-index address
computation (`a[i*4]` — an AGU sub-problem with its own literature),
inter-procedural / global-variable layout.

---

## 6. Build Targets

`CMakeLists.txt` declares each target commented out until its first source file
exists, so the tree always configures cleanly.

| Target       | Depends on            | Status |
| ------------ | --------------------- | ------ |
| `algorithms` | —                     | builds |
| `ir`         | algorithms            | todo   |
| `model`      | —                     | todo   |
| `pipeline`   | algorithms, ir, model | todo   |
| `agu-opt`    | pipeline              | todo   |
| `unit_tests` | algorithms, model     | todo   |

No LLVM link dependency. clang is invoked as an external process by the
harness; the C++ tree parses `.ll` text itself and builds with any C++17
compiler on any platform.

---

## 7. Roadmap

### Phase 1 — Model first, and alone

Implement `src/model/` (machine model + cost evaluator) and `src/algorithms/minla.cpp`
with **no IR involved**. Drive it from hand-written access graphs, including the
worked examples in the source papers. Deliverable: a table showing MWPC-optimal
and MinLA-optimal layouts diverging on a small graph, with costs under `R = 1`
vs `R = ∞`.

This is the whole contribution in miniature. If it does not show a divergence,
the thesis is wrong and everything downstream is wasted — so it goes first.

### Phase 2 — Correctness cases

Hand-checked unit tests per algorithm against known answers from the papers
(Briggs' diamond graph for optimistic coloring; a labeled expression tree for
Sethi-Ullman; interference graphs with known Briggs/George outcomes). Ground
truth comes from the papers, not from a reference implementation.

### Phase 3 — IR front end

`src/ir/`: `.ll` parse → 3-address IR → basic blocks → CFG → liveness → webs.
Integer, load/store, branch, call only. No floating point, no vectors. Validate
by round-tripping a handful of kernels and eyeballing block/liveness output.

### Phase 4 — Wire the pipeline

Stage driver end to end on real kernels. First real numbers.

### Phase 5 — Sweep

Sweep `M(G, A, R)` and report how each stage's contribution varies. This is the
headline result — a family of curves, not a single number.

---

## 8. Evaluation Methodology

**Metric: static address-arithmetic instruction count under the model**, plus
data-segment size. This is the standard metric in the offset-assignment
literature, which reports address instructions saved rather than wall-clock —
correctly so, since the effect is invisible on general-purpose hardware whose
displacement addressing modes make AGU cost identically zero.

**Two comparisons, both cheap because we own every stage:**

1. **Incremental ladder** — stages switched on one at a time, cumulatively.
   One table, one row per stage. Isolates each algorithm's contribution.

2. **Parameter sweep** — the same pipeline across `M(G, A, R)`. Produces claims
   of the form _"the algebraic-reorder stage contributes X% at A = 1 but
   collapses beyond A = 2"_, which is a finding, not a restatement.

**Key head-to-head:** classical MWPC layout vs. MinLA layout, both evaluated
under `R = 1`. The gap is the cost of the literature's flat-cost assumption on
unit-increment hardware — the number the paper is built around.

---

## 9. Benchmarks

DSP kernels are the field-standard input for this problem and stress it far
better than general-purpose code: tight loops, dense array access, high memory
traffic.

| Tier      | Kernels                                              | Why                                           |
| --------- | ---------------------------------------------------- | --------------------------------------------- |
| Primary   | FIR, IIR, dot product, LMS, matrix multiply, FFT     | DSPStone-style; comparable to published numbers |
| Secondary | Existing embedded-suite C benchmarks                 | Larger, control-flow-heavy, real programs      |

Access-graph edge weights are static estimates (transition counts) unless a
profile is available — matching the literature's default.

---

## 10. Related Work and Positioning

The citation chain, in order:

1. **Bartley 1992** — stack-frame layout for restricted addressing modes.
2. **Liao et al. 1995/1996** — formalizes SOA/GOA; access graph; MWPC; proves NP-completeness.
3. **Leupers & Marwedel 1996** — Tie-break SOA heuristic; GOA variable partitioning.
4. **Sudarsanam, Liao & Devadas 1997** — auto-increment range `−l..+l` with `k` address registers. **Closest prior art; must be read closely (§2).**
5. **Rao & Pande 1999** — least-cost access sequence via algebraic transformation.
6. **Atri, Ramanujam & Kandemir 2000** — Incremental-Solve-SOA.
7. **Zhuang, Lau & Pande 2003** — variable coalescence; access-graph simplification.
8. **Ottoni et al. 2001; Gebotys 1997** — address-register allocation for arrays.
9. _(this work)_ — distance-proportional cost for bounded-step AGUs; equivalence to MinLA; modern arrangement heuristics.

On the register-allocation side, Chaitin-Briggs and George-Appel IRC are
positioned against the modern state of the art — SSA/chordal-graph allocation
(Hack & Goos; Pereira & Palsberg, ~2005) and production greedy allocators — as
deliberate choices, since the classical formulation is what composes with the
storage-assignment stages.

---

## 11. Risks and Open Questions

| Risk                                                             | Mitigation                                                                 |
| ---------------------------------------------------------------- | -------------------------------------------------------------------------- |
| The MinLA equivalence is already stated in prior work            | Read Sudarsanam 1997 and Liao's TOPLAS version closely **before** Phase 3. Phase 1 is cheap enough to be worth doing regardless. |
| MWPC and MinLA layouts turn out to rarely diverge in practice    | This is itself a publishable negative result, but it caps the contribution. Phase 1 detects it in days, not weeks. |
| `.ll` parsing balloons in scope                                  | Restrict to integer/load/store/branch. Fall back to hand-written 3-address kernels — the algorithms do not care where the IR came from. |
| Static edge-weight estimates understate real behavior            | Report static counts as primary (matching the literature); note profile weighting as future work. |
| Sweep produces noise rather than a trend                         | The model is deterministic — no measurement noise exists. Any non-monotonicity is a real property worth explaining. |
