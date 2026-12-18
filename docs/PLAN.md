# A Hand-Built DSP Address-Code Compiler

**Compile C to a parameterized DSP machine model end to end — basic blocks
through offset assignment — with every stage implemented by hand from a
published algorithm.**

_Last updated: 2026-08-09_

---

## 0. Goal

Implement, by hand, a complete DSP address-code generation pipeline — C source
in, variable layout and address-code cost out. This is a personal
implementation project, not a research project: every algorithm used is
already published; nothing here is a novel contribution, and nothing needs to
be.

**What makes it worth doing well:** the material is genuinely interesting, and
a complete, correctly-validated, 11-stage pipeline — spanning six papers from
1970 to 2018, each implemented faithfully rather than approximated — is a
substantial engineering artifact in its own right. The bar is not "does this
teach anyone something new," it's "is this a complete, correct, honestly
validated piece of work."

**Deliverables:**

1. **A working artifact.** C in, variable layout and address-code cost out,
   with every stage attributable to a named paper and nothing hand-waved.
2. **A classical-vs-modern comparison per stage**, where a modern successor
   exists, measured in one harness on one corpus — not as a research result,
   but as the natural way to demonstrate that both the 1970s algorithm and its
   modern replacement are actually understood, not just one of them copied
   from a tutorial.

**Explicit non-goal:** a new algorithm, a novel result, or a claim that this
project's numbers tell anyone anything they didn't already know. Offset
assignment is a solved problem — exact ILP solvers exist that hit proven
optimality in milliseconds (Mallach 2015, `papers/06-offset-assignment/`).
This project uses that fact as a validation tool (§6 Phase 1), not as a target
to beat.

---

## 1. Design Decisions

### 1.1 LLVM is a C parser and nothing else

```
clang -O0 -emit-llvm -S bench.c -o bench.ll
```

That is LLVM's **entire** involvement. No optimization passes, no
LLVM-hosted register allocator, no LLVM link dependency anywhere in
`src/`. Delete LLVM from the toolchain and the only lost capability is
reading `.c` files — every optimization decision downstream is this
project's own code.

### 1.2 Do NOT run `mem2reg`

```llvm
; C source:  c = a + b;

; clang -O0, no mem2reg   ← what this pipeline wants
%1 = load i32, i32* %a          ; access to a
%2 = load i32, i32* %b          ; access to b
%3 = add i32 %1, %2
store i32 %3, i32* %c           ; access to c

; after mem2reg            ← would destroy the input
%3 = add i32 %a, %b             ; no memory operations at all
```

`mem2reg` deletes the loads and stores that offset assignment needs as its
access sequence. Leaving `alloca`s intact means the sequence `a, b, c` falls
directly out of the IR, with two consequences:

- **Phi nodes are rare or absent.** Values flow through memory rather than
  across merge points, so out-of-SSA translation is a minor cleanup, not a
  major stage.
- **Register allocation does the promotion.** Deciding which `alloca`s earn
  registers _is_ register allocation, and the ones that stay in memory are
  exactly the variables offset assignment operates on.

### 1.3 Non-SSA, deliberately

SSA is avoided rather than destroyed after construction — the pipeline never
builds it in the first place, since `mem2reg` is the step that would. This
keeps every stage below implementable by hand exactly as described in its
source paper — leader rules, CFG construction, liveness, webs, interference —
and matches the assumptions of the offset-assignment literature (Liao,
Leupers, Zhuang, Mallach all assume non-SSA three-address code with variables
in memory).

The cost is real: non-SSA interference graphs are not chordal, so SSA-based
register allocation and its modern spilling/coalescing successors are off the
table. Chaitin-Briggs (1994) stays as the allocator. The modernization lands
instead on the stages that are the actual subject of this project — expression
reordering and offset assignment (§4).

### 1.4 Cost model: flat per uncovered access, not distance-proportional

Every load/store bundles **one free** address-register modification of
magnitude ≤ `R`. Any larger movement costs **exactly one** explicit
address-arithmetic instruction — **regardless of distance**. This matches
real AGUs, which provide an explicit modify instruction with an immediate
operand (`ADAR AR,N` / `SBAR AR,N` on the DSPs this literature targets), so a
jump of any size costs one instruction, not one-per-unit-distance.

> Jünger & Mallach state this explicitly: modifications are free "if the
> offset to the new address is within a certain processor-specific
> autoin-/decrement range. **Otherwise, an explicit address arithmetic
> instruction is needed.**" Cost is defined as "the sum of the edge weights
> that are not in the cover" — flat per uncovered access-graph edge, never
> proportional to layout distance.

---

## 2. Machine Model

A parameterized abstract DSP, `M(G, A, R)`:

| Parameter | Meaning                                                  | Sweep values |
| --------- | -------------------------------------------------------- | ------------ |
| `G`       | general-purpose data registers                           | 4, 8, 16     |
| `A`       | address registers driving the AGU                        | 1, 2, 4, 8   |
| `R`       | bundled auto-modify range: AR may change by δ ∈ [−R, +R] | 1, 2, 4      |

```
SOA_cost(layout) = Σ  w(u,v)  over access-graph edges with |pos(u) − pos(v)| > R
GOA_cost         = Σ  SOA_cost(partition_i)  +  A       (one unavoidable initial load per AR)
```

`A = 1` is Simple Offset Assignment; `A > 1` is General Offset Assignment,
requiring both a variable→AR partition and a per-partition layout.

**Why an abstract model rather than a real target.** General-purpose hardware
(x86-64, ARM) has displacement addressing — `[base + disp]` — so the cost this
model measures is identically zero there; there is nothing to optimize on a
target that doesn't have the constraint. The model exists to make that
constraint real and sweepable.

---

## 3. Pipeline

```
bench.c
  │  clang -O0 -emit-llvm -S                          ← LLVM's only job
  ▼
bench.ll   (three-address, allocas intact, loads/stores explicit)
  │  src/ir/parse_ll        → flat instruction list
  ▼
┌─ HAND-BUILT FROM HERE ──────────────────────────────────────────┐
│ 1.  Three leader rules            → basic blocks                │
│ 2.  CFG construction              → control-flow graph          │
│ 3.  Liveness analysis             → live-in / live-out          │
│ 4.  Web construction              → atomic variables            │
│ 5.  Interference graph                                          │
│ 6.  Expression reordering         → access SEQUENCE             │
│ 7.  Coalescing                    → fewer copies                │
│ 8.  Register allocation           → who spills to memory        │
│ 9.  Access-sequence construction  → weighted access GRAPH       │
│ 10. Offset assignment (SOA/GOA)   → variable layout             │
│ 11. Cost evaluation under M(G,A,R)                               │
└───────────────────────────────────────────────────────────────┘
  ▼
cost report
```

---

## 4. Algorithms per Stage

Papers live in [`../papers/`](../papers/), organized by these stage numbers
(see `papers/README.md` for the full index, roles, and citation details).

| #    | Stage               | Classical (baseline arm)                                                                                                                  | Modern (comparison arm)                                                                                                                                                                                                                                                                  |
| ---- | ------------------- | ----------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1–2  | Blocks + CFG        | Dragon Book §8 leader rules                                                                                                               | — _(settled; no modern counterpart needed)_                                                                                                                                                                                                                                              |
| 3    | Liveness            | Dragon §9.2.5 Algorithm 9.14; Kildall 1973 (foundational lattice framework)                                                               | Cooper, Harvey & Kennedy 2004 — reverse postorder on the _reverse_ CFG for backward problems; converges in `d(G)+3` passes                                                                                                                                                               |
| 4–5  | Webs + interference | Standard construction from liveness                                                                                                       | — _(settled)_                                                                                                                                                                                                                                                                            |
| 6    | Expression reorder  | Sethi & Ullman 1970                                                                                                                       | **Required correction:** Appel & Supowit 1987 generalizes labeling to multiple register classes — the machine model has both `G` and `A` registers, which classical SU cannot express. **Modern:** Rawat et al. 2018 generalizes SU from trees to DAGs, which is what real code produces |
| 7    | Coalescing          | George & Appel 1996 (IRC, Briggs/George conservative tests)                                                                               | Park & Moon 2004 — coalesce aggressively first, then selectively undo. Non-SSA, outperforms IRC on move elimination. Bouchez, Darte & Rastello 2008 improves on both; optional, adopt only if Park-Moon lands cleanly                                                                    |
| 8    | Register allocation | Briggs, Cooper & Torczon 1994 (optimistic coloring)                                                                                       | — _(every modern successor — chordal/SSA coloring, PBQP, puzzle-solving — requires SSA form, which §1.3 rules out)_                                                                                                                                                                      |
| 9–10 | Offset assignment   | Liao 1996 (primary source: access graph, MWPC, NP-hardness proof); Leupers & Marwedel 1996 (Tie-break SOA, the field's standard baseline) | Jünger & Mallach 2013 — SOA → Maximum Weight Hamiltonian Path → Hamiltonian cycle → **TSP**, unlocking Lin-Kernighan/LKH. Zhuang & Pande 2010 adds coalescence-based simplification plus optimal post/pre-modification selection across basic blocks                                     |
| 11   | Cost model          | `src/model/` — implements §1.4/§2 directly                                                                                                | —                                                                                                                                                                                                                                                                                        |

Reference-only, not implemented: Mallach & Castañeda Lozano 2014 and Mallach
2015 (exact ILP — informs the validation approach in §6 Phase 1, not run as
part of the pipeline); Kandemir, Irwin, Chen & Ramanujam 2003 (address
register assignment given a fixed layout).

---

## 5. Repository Layout

```
src/
  algorithms/     pure C++17, no I/O, no IR dependency — unit-testable alone
                  DONE: sethi_ullman, cb_coloring, irc_coalesce, mwpc
    sethi_ullman.{h,cpp}     Sethi-Ullman + Appel-Supowit generalization
    cb_coloring.{h,cpp}      Chaitin-Briggs optimistic coloring
    irc_coalesce.{h,cpp}     George-Appel IRC
    mwpc.{h,cpp}             Liao greedy path cover
    soa_tsp.{h,cpp}          Jünger-Mallach transformation + Lin-Kernighan  [not yet started]
  ir/             .ll parse → three-address IR, blocks, CFG, liveness, webs  [not yet started]
  model/          machine model M(G,A,R) + cost evaluator                    [done]
  pipeline/       stage driver                                               [not yet started]
tools/            agu-opt CLI entry point                                    [not yet started]
harness/          Python: benchmark runs, parameter sweep, reporting         [not yet started]
tests/            hand-checked cases taken from the papers                   [done for algorithms/ and model/]
benchmarks/       DSPstone kernel C sources
papers/           reference PDFs, indexed by stage — see papers/README.md
docs/             this plan
archive/          superseded LLVM-plugin design (see archive/llvm-pipeline/); kept for reference, not built
results/          measurement output (not tracked)
```

**Invariant:** `src/algorithms/` never includes from `src/ir/` or
`src/model/`. It stays a library of paper algorithms exercisable on
hand-built graphs, independent of where the IR came from.

`CMakeLists.txt` declares the `ir`/`pipeline`/`agu-opt`
targets commented out, each keyed to the source files that will populate it —
uncomment as each is built, per the roadmap below.

---

## 6. Roadmap

### Phase 1 — Cost model and SOA/GOA solvers, validated first

Implement `src/model/` and the SOA/GOA solvers (`src/algorithms/soa_tsp.*`
plus the existing `mwpc.*`), driven **directly from access sequences, no IR
involved**. Validation uses three self-contained tiers:

1. **Brute-force oracle.** A layout is a permutation of `n` variables
   (reversal is equivalent, so `n!/2` distinct layouts). Exhaustive search
   gives _provably_ optimal cost for `n ≤ 10–11` — 0.15–0.25 s at `n = 10`, 1.7–2.5 s
   at `n = 11` — covering most individual basic blocks and small DSP kernels
   outright. Primary correctness check; needs no external data. Kept as
   brute force deliberately rather than replaced by a faster exact method
   (e.g. Held-Karp DP) — see the deliverable below for why.
2. **Hand-worked paper examples**, shared with Phase 2 below.
3. **External plausibility check.** `papers/06-offset-assignment/junger-
mallach2013-soa-as-traveling-salesman.pdf`, Table 4, reports aggregate SOA
   cost on a `dspstone` subset (23 instances): `OFU=1442, Liao=1113, ...,
optimal=1067` — a ~4.3% Liao-to-optimal gap. Since DSPstone is also this
   project's own corpus (§8), this project's Liao-greedy implementation
   landing in a comparable range is a legitimate sanity check — not exact
   parity, since the extraction toolchains differ, but a real cross-check.

Doing this first means every later number rests on a solver known to be
correct, and it is the phase most likely to expose a misunderstanding of the
cost model while it is still cheap to fix.

**Deliverable: a brute-force-vs-heuristic timing table.** For the walkthrough
example(s) and a handful of DSPstone blocks near the `n=10–11` ceiling, report
`n`, brute-force time, greedy/heuristic time, and the optimality gap between
them. This does double duty: it's the validation evidence for Phase 1, and it's
a concrete, legible demonstration of _why_ the field needed heuristics at all
— the combinatorial blow-up from `n=10` (0.2 s) to `n=12` (about 20 s, and
another 13× per added variable) next to a heuristic solving the same instance in microseconds. For the
small worked examples specifically (Zhuang Fig. 1, Jünger-Mallach Fig. 1),
brute force is also the more honest choice, not just the simpler one — a
reader can verify "provably optimal" by the argument "every layout was tried,"
without needing to trust a DP recurrence's correctness.

### Phase 2 — Correctness cases

Hand-checked unit tests per algorithm, ground truth taken from the papers
themselves: Briggs' diamond graph for optimistic coloring, a labeled
expression tree for Sethi-Ullman, interference graphs with known
Briggs/George coalescing outcomes.

### Phase 3 — IR front end

`src/ir/`: `.ll` parse → flat three-address list → leader rules → CFG →
liveness → webs → interference. Integer, load/store, branch, call only. No
floating point, no vectors.

### Phase 4 — Wire the pipeline

Stage driver end to end on DSPstone kernels. First full-pipeline numbers.

### Phase 5 — Comparison arms and sweep

Classical vs. modern per stage (§4); then sweep `M(G, A, R)` (§2).

---

## 7. Evaluation

**Primary metric:** static address-arithmetic instruction count under the
model, plus data-segment size.

**Two experiments:**

1. **Classical vs. modern, per stage.** One stage swapped at a time,
   everything else held fixed.
2. **Parameter sweep** across `M(G, A, R)`.

**Baseline discipline.** Every comparison is against a published baseline —
Tie-break SOA for offset assignment, George-Appel for coalescing — never
against "no optimization." A large win over an unoptimized baseline is not
evidence of anything.

---

## 8. Benchmarks

| Tier      | Source                                                         | Purpose                                                                                       |
| --------- | -------------------------------------------------------------- | --------------------------------------------------------------------------------------------- |
| Primary   | **DSPstone** kernels — FIR, IIR, dot product, LMS, FFT, matrix | Full-pipeline runs; also the corpus the Phase 1 plausibility check (§6) is comparable against |
| Secondary | Existing embedded-suite C sources                              | Larger, control-flow-heavy programs                                                           |

Access sequences come from running the Phase 3 IR front end over these C
sources — there is no separate benchmark file to obtain; generating the
corpus is a side effect of building the front end. Edge weights are static
transition counts unless a profile is available, matching the literature
default.

---

## 9. Open Items

Tracked in full in [`../papers/README.md`](../papers/README.md).

- **Huynh, Amaral, Berube & Touati 2011** (_ACM TECS_) — deepens the ARA/SOA
  related-work discussion. Not obtained; not blocking anything.
- The original **OffsetStone** dataset is confirmed unrecoverable (its host
  domain went offline 2014–2015). Not an open item — §6 Phase 1's validation
  approach was designed without depending on it.

---

## 10. Risks

| Risk                                    | Mitigation                                                                                                                                                                    |
| --------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `.ll` parsing balloons in scope         | Restrict to integer/load/store/branch. Fall back to hand-written three-address kernels — the algorithms do not care where the IR came from                                    |
| Modern-vs-classical deltas are noise    | Report them as noise. A null result honestly reported is a valid outcome, and the harness itself is what has value                                                            |
| Scope creep back toward a novelty claim | The contribution is the artifact and the comparison. Any new-algorithm idea gets checked against real ISA documentation and the primary literature before it enters this plan |
| Residual phi nodes mishandled           | Rare at `-O0` without `mem2reg` (§1.2), but not zero. Follow Boissinot et al. 2009 (`papers/out-of-scope/`) for the lost-copy and swap cases rather than improvising          |

---

## Additional

Implement more DSP constraints in the model, such as:

- processor units
- instruction latencies
- memory ports

Maybe implement VLIW
