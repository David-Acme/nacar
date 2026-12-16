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

`GraphBuilder` collects cells and edges. `freeze()` validates them, computes levels and
returns a `FrozenGraph` of flat arrays. A frozen graph never changes.

Level: a source has level 0. A derived cell has level 1 plus the largest level of its
inputs, and a derived cell with no inputs has level 1. A derived cell is never level 0, so
a cell's kind follows from its level.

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

Each derived cell has two marks.

- `stale`: the cell may need evaluation. It is set by a push from a written source.
- `input-changed`: an input changed since the cell was last evaluated. It is set when a
  source is written, or when an input is evaluated and reports a change.

A written source pushes `stale` to all its transitive dependents. The push is iterative,
with a work stack sized to the cell count, and it stops at a cell that is already stale.
The source's direct dependents also get `input-changed`.

Settling evaluates a set of roots. The roots are the observed cells at a commit, or the
single cell of a read.

1. Collect the needed cells: every stale root, and every stale input of a needed cell,
   transitively. The walk is iterative.
2. Sort the needed cells by level, then by cell id. The order is deterministic.
3. For each needed cell in that order: when it has `input-changed` and `evaluate` returns
   `true`, stamp it with the current transaction and mark its dependents `input-changed`.
   Then clear its marks.

Because the needed cells come in level order, every input of a cell is settled before the
cell is evaluated. No cell sees one input at its new value and another at its old value.
A cell whose inputs did not change is never evaluated, and its dependents are not marked,
which is the equality cut-off.

Source: the push-dirty, pull-lazy and equality cut-off scheme follows the Reactively
design (github.com/milomg/reactively, README): dirty notifications are pushed down the
graph, elements run on demand when a leaf reads them, and dependents rerun only when the
equality check fails. The level-ordered settle is this module's variant. It replaces
Reactively's recursive demand with the ordering that ADR 0008 requires.

Invariants that the algorithm keeps:

- A stale cell's dependents are stale. A push stops early only at a stale cell, so it
  relies on this.
- A clean cell's inputs are clean. Settling clears a cell only after its stale inputs.
- Settling clears a cell's marks when it runs. Writes are refused after a derived read in
  the same transaction, so a cell is evaluated at most once per transaction.

## Transactions and reads

`begin()` opens a transaction, `commit()` closes it. Reads and writes need an open
transaction. Writes outside one are refused with `runtime.no-transaction`.

`write(source)` records that the source changed and pushes its dependents stale. It does
not evaluate anything. Writing a derived cell is refused with `runtime.not-a-source`.

`read(cell)` brings a derived cell up to date and returns. It evaluates only the stale
cells the cell needs, in level order. The caller then reads the value from its own
storage. Inside a transaction a read returns the value after every write made so far in
that transaction, so it is read-your-writes. Reading a source evaluates nothing and is
allowed at any time in a transaction.

`write` after the first derived `read` of the same transaction is refused with
`runtime.write-after-read`. The refusal keeps the rule that each cell is evaluated at most
once per transaction: a write after a read would make a cell that was already evaluated
stale again. A frame writes first, then reads and commits, so the frame never hits this
rule.

`observe(cell)` marks a cell as observed: the scene reads it. It can be called at any
time. Observing a stale cell means the next commit evaluates it.

`commit()` settles every stale observed cell, then returns the observed cells whose value
changed in this transaction. It returns a `std::span` over storage that the graph owns.
The span is valid until the next commit. A commit with no writes and no newly observed
stale cell evaluates nothing and touches no cell. A stale cell that nothing observes is
not evaluated at commit. It stays stale until a read or a later commit needs it.

The changed cells come back in observation order. A source that is observed and written
in the transaction is returned too.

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
| `GraphBuilder::freeze()` | `Result<FrozenGraph>` | Validates, then computes levels. |
| `Graph(FrozenGraph, Evaluator&)` | | The evaluator must outlive the graph. |
| `observe(cell)` | `Result<void>` | |
| `begin()` | `Result<void>` | |
| `write(source)` | `Result<void>` | |
| `read(cell)` | `Result<void>` | |
| `commit()` | `Result<std::span<const CellId>>` | Changed observed cells. |
| `liveBytes()` | `std::size_t` | Sum of the sizes of the arrays in use. |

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

The design allows no allocation in `write`, `read` or `commit` after `freeze`. Every buffer
is reserved to the cell count when the graph is constructed, and each cell enters a buffer
at most once per operation. This is not measured yet. The zero-allocation test needs the
allocation counter from base-memory, which this branch does not have. That test covers
the success paths only, not the error paths.

## Memory per cell

The frozen graph stores, per cell:

| Array | Bytes per cell | Bytes per edge |
|---|---|---|
| `levels` | 4 | |
| `bindings` | 4 | |
| `inputBegin` | 4 | |
| `inputs` | | 4 |
| `dependentBegin` | 4 | |
| `dependents` | | 4 |

The graph adds, per cell: `flags` (1 byte), `changedAt` (8 bytes). An observed cell adds 4
bytes to the observed list.

Live bytes are the bytes of the elements in use. Capacity is larger: the work, needed,
changed and observed buffers each reserve one entry per cell. The benchmark reports the
figures measured for the example in the Benchmark section below.

## Benchmark

The benchmark is information only. Nothing gates on it. The test is hidden with the tag
`[.bench]`, so ctest does not run it. To run it:

```
build/release-bench/tests/unit/nacar-test-runtime-reactive "[.bench]"
```

The measured graph has 100 sources and 10,000 derived cells. Each derived cell reads three
cells chosen at random from the cells before it (seed 20261611), and all derived cells are
observed. One commit is: begin, write one random source with a new value, commit. Each
process runs five timed runs of 200 commits and prints the median of the five run means.

Five processes were run on the release build (CMake Release with the conan release
toolchain). Other agents shared the machine, and the load was not controlled.

| Process | Median ns per write and commit |
|---|---|
| 1 | 1,976,908 |
| 2 | 1,986,977 |
| 3 | 2,443,120 |
| 4 | 2,574,564 |
| 5 | 1,983,586 |

The median of the five processes is 1,986,977 ns, about 2.0 ms. The spread from 1.98 to
2.57 ms is machine load, not a property of the algorithm.

Evaluations per commit: 8,910.19, the same in every process. One write touches about 89%
of the derived cells, so this is a dense case. The average cost is about 223 ns per
evaluation (1,986,977 / 8,910.19).

Live bytes per cell: 52.72. The memory table gives 16 bytes per cell for the frozen
arrays, 8 bytes per edge (30,000 edges here), 9 bytes per cell for flags and stamps, and
4 bytes per observed cell.

The target from the brief is under 0.1 ms per write and commit for a few thousand bindings.
This graph has 10,000 derived cells and takes about 20 times the target. That is a
different scale, so this run does not show whether the target is met at a few thousand
bindings. It shows that the target is not met at 10,000. The graph was not profiled. Two
costs are suspected and not measured: the sort of the needed cells on every settle, and
the scan of the observed list in commit. The benchmark evaluator keeps inputs in a vector
of vectors, which may add cache misses.

## Not decided

These choices are provisional. The owner decides them in ADR 0024 (its Open items).

- Transaction boundary: the rule above assumes one transaction per frame, with writes
  first and reads or the commit after them. The proposal does not fix when a transaction
  starts and ends (ADR 0024, "Transaction boundary").
- Pull-lazy against level order: settling evaluates the stale ancestors of the cells it
  needs, in level order. A stale cell that nothing needs stays stale, with no time limit.
  The proposal does not say how a read outside a frame evaluates a dirty binding
  (ADR 0024, "Pull-lazy and level order"). This module refuses reads outside a
  transaction, so it does not answer that question.
- Initial values: a frozen graph starts clean, and the caller supplies derived values.
  Whether the graph should instead evaluate every derived cell once at first use is not
  decided.
- Equal writes to a source: the graph cannot compare source values, so a write always
  flags direct dependents for evaluation. A caller that writes an equal value pays one
  evaluation per direct dependent. Whether the caller or the graph should suppress such
  writes is not decided.
- Change format: the commit returns cell ids, not range diffs or move counts. ADR 0024
  (Open, "Change format") says the two formats must agree.
