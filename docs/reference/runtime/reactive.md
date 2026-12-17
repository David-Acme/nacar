# Reactive graph

The reactive graph is the static dependency graph of layer 5 (`src/runtime/reactive/`).
It says which derived cells must be evaluated after a source changes, and in what order.
It owns no values. The caller stores them and answers each evaluation request.

The module is private. It has no public header and no C ABI function yet. The bytecode
execution path of ADR 0008 will implement the evaluator. Tests implement it over a vector
of `int64_t`.

## Scope and threading

The graph is single-threaded. Nothing else touches it, so it has no locks and no atomics,
and a thread sanitizer run is not needed. ADR 0024 summarizes proposal §9.3 as one
transaction per frame: events write sources during the frame, the frame reads or commits,
and no other thread takes part.

## Cells and the frozen graph

A cell is either a source or a derived cell.

- A source is written by an action. It has no inputs.
- A derived cell is the result of a binding. It has a binding index that the evaluator
  understands, and it lists its inputs with edges.

`GraphBuilder` collects cells and edges. `freeze()` validates them, computes a level for
each cell and returns a `FrozenGraph` of flat arrays. A frozen graph never changes.

Level: a source has level 0. A derived cell has level 1 plus the largest level of its
inputs, and a derived cell with no inputs has level 1. `freeze()` sorts the cells by level,
then by cell id, and numbers them with a position: the position of a cell is its index in
that order. Sources take the first `sourceCount()` positions. Every input has a smaller
position than the cell that reads it, so the position order is a valid evaluation order.

Build checks, each with its own error code in `nacar::runtime_errors`:

| Code | Rule |
|---|---|
| `runtime.cycle` | The edges contain a cycle, including a cell that reads itself. |
| `runtime.unknown-cell` | An edge names a cell that was not added. |
| `runtime.edge-into-source` | An edge ends at a source. |

The graph is validated in `freeze()`, not in `addEdge`, so one place reports every rule.

## Evaluator

```cpp
class Evaluator
{
public:
  virtual ~Evaluator() = default;
  virtual bool evaluate(BindingIndex binding) = 0;
};
```

The graph calls `evaluate(binding)` when a derived cell must be recomputed. The evaluator
computes the new value, stores it wherever its values live, and returns `true` when the
stored value differs from the previous one. The return value is the equality check. The
graph uses it for the cut-off and never reads a value.

The graph does not hold values because the values belong to the layer that understands
their types. The interpreter knows whether a value is a number, a string or a list. The
graph only needs one bit per evaluation. This keeps the graph free of type parameters and
of allocation, so any value representation works.

The caller stores the initial values of derived cells. A frozen graph starts clean: nothing
is evaluated until a source is written or a cell is read.

## Algorithm

The state is three bitsets over positions, one bit per cell, plus a few flags.

- `dirty`: the cell has an input that changed and has not been processed yet. A written
  source sets its own bit. A processed cell sets the bit of each of its dependents.
- `needed`: the cell is observed, or it feeds a needed cell. The set is closed upward: an
  input of a needed cell is needed. `observe` extends it by walking up the not yet needed
  inputs, so the walk costs at most one visit per cell over the life of the graph. Nothing
  removes a cell from the set.
- `observed`: the cell was passed to `observe`.

`settle(mask)` visits the set bits of `dirty & mask` from the lowest position upward. The
word scan uses `std::countr_zero`, so the cost is O(cells / 64 + the number of set bits).
For each dirty cell it clears the bit and calls `process`:

1. A source reports itself as changed if it is observed and was written in this
   transaction. A source does not evaluate anything.
2. A derived cell calls `evaluate`. When `evaluate` returns `false`, nothing else happens.
   This is the equality cut-off: its dependents are not marked, and they are not evaluated
   unless another input changed. When it returns `true` and the cell is observed, the cell
   is reported.
3. In both cases, for a changed cell, each dependent gets its `dirty` bit set.

Because every dependent has a larger position, and the scan goes upward, every input of a
cell is settled before the cell is evaluated. No cell sees one input at its new value and
another at its old value.

`commit()` settles `needed` only when something may be dirty, which is a write to a needed
source or a dependent marked dirty while it was needed. A commit with nothing pending returns
without touching a cell. A dirty cell that nothing needs keeps its bit and is not
evaluated. It stays dirty until a read or a later commit needs it.

The design is a push-dirty, pull-lazy scheme. The article "Super Charging Fine-Grained
Reactive Performance" by Milo Mighdoll (https://milomg.dev/2022-12-01/reactivity) describes
the same two ideas, with dirty and check marks pushed down the graph and reactive elements
evaluated only when needed. Its equality example, for Preact, is the cut-off used here.
The position-ordered settle replaces recursive demand with a static order, which is the
ordering ADR 0008 requires. It is this module's own design.

Invariants that the algorithm keeps:

- Every needed cell has all of its inputs needed.
- After a commit, no cell is both dirty and needed.
- A cell is evaluated at most once per transaction, because writes are refused after a
  derived read in the same transaction (see below).

## Transactions and reads

`begin()` opens a transaction, `commit()` closes it. Reads and writes need an open
transaction. Writes outside one are refused with `runtime.no-transaction`.

`write(source)` is O(1). It sets the source's dirty bit and, when the source is needed,
marks the graph so that the next commit settles. It does not walk the cone of dependents.
Propagation happens in the position-ordered settle, and only through cells whose value
changed. The alternative, an eager walk at write time, costs the size of the cone even when
the equality cut-off would stop the propagation after one cell. The eager walk was not
implemented or measured, so this choice is argued, not benchmarked.

`read(cell)` brings a derived cell up to date. It collects the cell's ancestors with a
walk over every input, then settles only those ancestors, in position order. Its cost is the
size of the ancestor closure, plus the cell count divided by 64 for clearing the scratch
bitset. A read is not on the commit path. Reading a source evaluates nothing and is allowed
at any time in a transaction. The caller reads the value from its own storage. Inside a
transaction a read returns the value after every write made so far, so it is
read-your-writes.

`write` after the first derived `read` of the same transaction is refused with
`runtime.write-after-read`. The refusal keeps the rule that each cell is evaluated at most
once per transaction: a write after a read would make a cell that was already evaluated
dirty again. A frame writes first, then reads and commits, so the frame never hits this
rule.

`observe(cell)` marks a cell as observed and needed. It can be called at any time. If the
cell is dirty, the next commit settles it. An observed cell that is stale is evaluated by
the next commit.

`commit()` settles the needed dirty cells, closes the transaction, and returns the observed
cells whose value changed in this transaction. The cells come back in position order: by
level, then by cell id. A source is returned when it is observed and written in the
transaction. The returned `std::span` is owned by the graph. It stays valid until the next
`begin()`, not until the next commit. A caller that keeps the span across `begin()` reads
stale data.

## Two-way bindings

`<=>` needs no cell in this graph. The compiler makes both sides refer to one slot (S3
§11.5, `docs/spikes/s3-lang.md`). Two derived cells that read one source therefore behave
as one storage. The test `Two derived cells that read one source share its storage` in
`tests/unit/runtime-reactive-graph-test.cc` shows it.

## API

| Call | Result | Notes |
|---|---|---|
| `GraphBuilder::addSource()` | `CellId` | |
| `GraphBuilder::addDerived(binding)` | `CellId` | |
| `GraphBuilder::addEdge(from, to)` | `void` | `from` is read by `to`. Checked in `freeze`. |
| `GraphBuilder::freeze()` | `Result<FrozenGraph>` | Validates, then computes levels and positions. |
| `Graph(FrozenGraph, Evaluator&)` | | The evaluator must outlive the graph. |
| `observe(cell)` | `Result<void>` | |
| `begin()` | `Result<void>` | Clears the previous commit's changed list. |
| `write(source)` | `Result<void>` | O(1). |
| `read(cell)` | `Result<void>` | Cost of the ancestor closure. |
| `commit()` | `Result<std::span<const CellId>>` | Changed observed cells, by position. Valid until the next `begin()`. |
| `liveBytes()` | `std::size_t` | Allocated capacity of every array, in bytes. |

## Errors

Every error is in `nacar::runtime_errors`. Match one with `nacar::is`.

| Code | When |
|---|---|
| `runtime.cycle` | `freeze` finds a cycle. |
| `runtime.unknown-cell` | An edge, an observe, a write or a read names a cell that does not exist. |
| `runtime.edge-into-source` | An edge ends at a source. |
| `runtime.not-a-source` | A write names a derived cell. |
| `runtime.no-transaction` | A write, read or commit runs outside a transaction. |
| `runtime.transaction-open` | `begin` runs while a transaction is open. |
| `runtime.write-after-read` | A write follows a derived read in the same transaction. |

The design allows no allocation in `write`, `read` or `commit` after `freeze`. The work,
changed and writes buffers are reserved when the graph is constructed, and each cell enters
a buffer at most once per operation. This is not measured yet. The zero-allocation test
needs the allocation counter from base-memory, which this branch does not have. That test
covers the success paths only, not the error paths.

## Memory per cell

The frozen graph stores, per cell (N cells, E edges):

| Array | Bytes per cell | Bytes per edge |
|---|---|---|
| `position` (cell to position) | 4 | |
| `cellAt` (position to cell) | 4 | |
| `bindings` | 4 | |
| `inputBegin` | 4 | |
| `dependentBegin` | 4 | |
| `inputs` | | 4 |
| `dependents` | | 4 |

The graph adds five bitsets (`dirty`, `needed`, `observed`, `scratch`, `written`), one bit
per cell each, so 5 bits per cell rounded to 64-bit words. The graph also reserves a work
stack of one entry per cell, a changed list of one entry per cell, and a writes list of one
entry per source.

`liveBytes()` counts allocated capacity, not elements in use. The benchmark prints the
figure divided by the cell count.

## Benchmark

The benchmark is information only. Nothing gates on it. The tests are hidden with the tag
`[.bench]`, so ctest does not run them. To run one:

```
build/release-bench/tests/unit/nacar-test-runtime-reactive "Benchmark: ten thousand random*"
```

There are three cases. Each process runs five timed runs and prints the median of the run
means.

- (a) Random: 100 sources and 10,000 derived cells. Each derived cell reads three cells
  chosen at random from the cells before it (seed 20261611). All cells are observed. One
  commit writes one random source. One write evaluates about 8,911 cells, which is 89% of
  the derived cells, so this is a dense case.
- (b) Local fan-out: 500 sources and 10,000 derived cells. Derived cell `j` reads source
  `j % 500`, so one write reaches about 20 cells.
- (c) Empty: a `begin` and a `commit` with no write, on the graph of (b).

The process used release, with the conan release toolchain. Each case runs in five
processes, and each process reports the median of its five timed runs. The tables give the
median of those five process medians, and the range across the five processes.

Case (a) prints two numbers. "Graph + evaluator" is the commit with the benchmark evaluator.
"Graph only" replays the results that a recording pass logged, so the graph does the same
work with no evaluator. The replay fails the test if it does not consume exactly the logged
results.

Budget at this commit, measured with the benchmark as committed here:

| Measure | Target | Median of 5 | Range of 5 |
|---|---|---|---|
| (a) graph + evaluator, ns per write and commit | at most 0.3 ms | 293,428 | 283,774 to 321,691 |
| (a) graph only, ns per write and commit | reported | 150,901 | 148,624 to 154,510 |
| (b) local, ns per write and commit | at most 5 µs | 853 | 774 to 1,067 |
| (c) empty begin and commit, ns | reported | 5.97 | 5.75 to 8.98 |
| (a) live bytes per cell | at most 52.72 | 52.43 | the same in every run |

Load of these runs: the 1-minute load average, read from `/proc/loadavg` before and after
each process, was 13.2 to 13.6 on 16 vCPUs. The 5-minute average was about 20.5 and the
15-minute about 22.7. At this load, (a) graph + evaluator meets 0.3 ms at the median and
misses it at the top of its range. The graph alone takes about 0.15 ms. (b) meets 5 µs.

The figures below were taken at a load of about 33, so they are not comparable with the
budget table. "Before" is the first round of this module (commit `0e49019`). Five processes
per case were run before and after, interleaved (before, after, before, ...).

| Case | Before (median of 5) | After (median of 5) | Range after |
|---|---|---|---|
| (a) random, ns per write and commit | 2,682,000 | 594,000 | 577,000 to 645,000 |
| (b) local, ns per write and commit | 44,050 | 1,755 | 1,698 to 1,917 |
| (c) empty begin and commit, ns | 9.6 | 13.2 | 12.5 to 13.5 |

At that load (a) was 0.59 ms, above the target, and (b) was 1.75 µs, below it. The empty
commit was about 3.6 ns slower than before. Its cost is still O(1): it clears an empty list
and returns.

Live bytes per cell for (a): 52.43 with capacity counted (before: 52.72 with the old
element-count measure; after with the same element-count measure: 48.05). The table above
gives 20 bytes per cell plus 8 bytes per edge (about 3 edges per cell here, so 23.8), plus
0.6 bytes of bitsets, plus 4 bytes of work stack and 4 bytes of changed list per cell.

### Where the time goes

Each measured commit is split in two with a recording evaluator. The benchmark evaluator
runs once and writes its results to a log. The same commits are then replayed with an
evaluator that returns the logged results, so the graph does the same work with no
evaluator cost. The difference is the cost of the benchmark evaluator. The split below is from three
interleaved runs of a lab copy at a load of about 30. The committed benchmark now reports the
same split for case (a), in the budget table above, at a lower load, so the two are not
comparable.

| Version | Record (graph + bench evaluator), ms | Replay (graph only), ms | Evaluator, ms |
|---|---|---|---|
| Before | 2.66 to 2.71 | 1.81 to 1.89 | about 0.8 |
| After | 0.68 to 0.71 | 0.26 to 0.27 | about 0.43 |

The graph's own cost fell about 7 times. About 60% of the commit in the after version is the
benchmark evaluator, which keeps inputs in a vector of vectors. The evaluator's cost in the
before run is larger because the before graph most likely evicted the evaluator's data from the cache. That
explanation was not measured directly.

gprof was used for a flat profile, because `perf` and `callgrind` are not installed on the
machine. The profile was built with `-pg`, `-fno-inline`, and LTO on. The attribution is
unreliable across inlining (for example, a function with 139 million calls is not a real
count), so the table is for orientation only.

| Before, self time (random case) | Share |
|---|---|
| `BenchEvaluator::evaluate` | 23% |
| `FrozenGraph::level` (comparator input of the sort) | 10% |
| `Graph::write` (eager cone walk) | 7% |
| `Graph::settle` and its sort helpers | about 10% |

| After, self time (random case) | Share |
|---|---|
| `Graph::process` (includes the evaluator call if the compiler inlined it) | 64% |
| `Graph::markDependents` | 10% |
| `FrozenGraph::binding` | 4% |

Experiments that did not change the result:

- Packing the per-position metadata into one array of 16-byte nodes: no measurable change
  in the random case. Not kept.
- Removing the libstdc++ assertions from the graph's translation unit (`-U_GLIBCXX_ASSERTIONS`,
  scratch build only): the graph's replay cost fell from about 270 to 210 microseconds, about
  25% of the graph-only path, at a load of about 30. The project keeps `-D_GLIBCXX_ASSERTIONS`
  on. That is the project's hardening posture, and the owner decided to keep it on at this
  cost. The flag is not changed here.

Mutation checks: 18 mutants of the algorithm were applied one at a time to the debug build.
Seventeen were killed by a test (one of them by a timeout). The one that survived is a
performance-only change, which removes the early exit when nothing was written. No test
can see it. Case (c) is where it would show, but that was not measured.

## Not decided

These choices are provisional. The owner decides them in ADR 0024 (its Open items).

- Transaction boundary: the rule above assumes one transaction per frame, with writes
  first and reads or the commit after them. The proposal does not fix when a transaction
  starts and ends (ADR 0024, "Transaction boundary").
- Pull-lazy against level order: settling evaluates the dirty needed cells in position
  order. A dirty cell that nothing needs stays dirty, with no time limit. The proposal does
  not say how a read outside a frame evaluates a dirty binding (ADR 0024, "Pull-lazy and
  level order"). This module refuses reads outside a transaction, so it does not answer
  that question.
- Initial values: a frozen graph starts clean, and the caller supplies derived values.
  Whether the graph should instead evaluate every derived cell once at first use is not
  decided.
- Equal writes to a source: the graph cannot compare source values, so a write always
  flags direct dependents for evaluation. A caller that writes an equal value pays one
  evaluation per direct dependent. Whether the caller or the graph should suppress such
  writes is not decided.
- Change format: the commit returns cell ids, not range diffs or move counts. ADR 0024
  (Open, "Change format") says the two formats must agree.
- Read cost: a derived read walks the ancestor closure on each call. A cache of the closure
  would remove that cost but adds state to keep consistent. Not decided.
- Eager cone walk not measured: the write is lazy, as argued in "Transactions and reads". An
  eager walk at write time was not implemented, so its cost was not measured.
