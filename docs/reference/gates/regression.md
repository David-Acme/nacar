# Regression gates

Two gates compare a head tree with a base tree built in the same job, on the
same runner. The decision and its reasons are in
[ADR 0033](../../decisions/0033-cpu-performance-gate.md).

- `nacar-gate instructions <head-root> <base-root>` counts the instructions of
  each benchmark under Valgrind cachegrind. Its budget kind is `instructions`.
- `nacar-gate wall-clock <head-root> <base-root>` compares the timing metrics of
  each benchmark with a two-sided Mann-Whitney U test over interleaved runs. Its
  budget kind is `wall-clock`.
- `nacar-gate benchmark-targets <instructions|wall-clock> <root>` prints the
  distinct benchmark targets of the Linux budgets of that kind, one per line and
  sorted. CI builds exactly these targets, so a budget adds its benchmark to CI
  without an edit to `.github/workflows/perf.yml`.

Sources are in `tools/gates/regression-gate.{hxx,cc}`, the test statistic is
`mannWhitneyPValue` in `tools/gates/budget-math.{hxx,cc}`, the manifest reader is
in `tools/gates/benchmark-manifest.{hxx,cc}`, and the table printer is in
`tools/gates/report.{hxx,cc}`. Their fixtures are the `gate-instructions-*` and
`gate-wall-clock-*` tests in `tests/gates/CMakeLists.txt`, driven by
`tests/gates/two-root-check.cmake`. The `benchmarkTargets` function and the
gates share one selection, `linuxBudgetsOf`, so they cannot disagree about which
budgets apply. Its fixtures are the `gate-benchmark-targets-*` tests, driven by
`tests/gates/benchmark-targets-check.cmake`.

## Inputs

Each root must hold a release build:

- `<root>/build/release/nacar-benchmarks.txt`, written by CMake. Each line is
  the absolute path of a benchmark executable, then `|` and its arguments.
- the executable of each benchmark that the budgets name.

The budgets are read from the head root, `<head>/budgets/budgets.toml`. A budget
with kind `instructions` or `wall-clock` applies only to `linux`.

## What the gates do

For each budget of the kind, for its target:

1. If the target is not registered in the head manifest or not in the base
   manifest, the gate prints `... is not registered in head|base, pending` and
   does not count the budget. A pending budget is not a failure.
2. If a binary of the target is missing, the gate exits 2 with `BUILD_MISSING`.
3. `instructions` runs `valgrind --tool=cachegrind --cache-sim=no
   --cachegrind-out-file=<scratch>/<side>-<name>.cachegrind
   --log-file=<scratch>/<side>-<name>.valgrind.log <binary> <arguments>` for the
   base and then for the head. The scratch directory is
   `<head>/build/release/gate-regression`. The gate reads the `summary:` line of
   the cachegrind file. The count of the head must be at most the count of the
   base plus `margin_percent` of it. The gate prints one row:
   `instructions  count  <head>  <base>  <limit>  ok|OVER`.
4. `wall-clock` runs the benchmark 30 times per side, in the order base then
   head on even runs and head then base on odd runs. Each run has its own
   metrics file. For each metric, the gate needs 30 values per side, all in the
   unit of the budget. It runs the two-sided Mann-Whitney U test and prints the
   p-value, `alpha` and the margin. The head is regressed when the p-value is
   below `alpha` and the head median is above the base median times
   `(100 + margin_percent) / 100`.

Exit codes: 0 when every budget passes, 1 when a budget is regressed or a sample
is missing or has the wrong unit, and 2 for an error such as a failed benchmark,
a failed Valgrind run, a malformed metric line, a missing binary or a missing
cachegrind summary.

## Budget fields

```toml
[[budget]]
name = "scene-instructions"
kind = "instructions"
target = "nacar-bench-scene"
unit = "count"
margin_percent = 0.1
platforms = ["linux"]

[[budget]]
name = "scene-colour-update-wall"
kind = "wall-clock"
target = "nacar-bench-scene"
metric = "colour-update-ns"
unit = "ns"
margin_percent = 5
alpha = 0.0025
platforms = ["linux"]
```

`instructions` needs unit `count`. `wall-clock` needs a `metric`, unit `ns`, and
`alpha` strictly between 0 and 1. A budget with a missing or invalid field is
rejected when the file is read.

## Running them

```sh
PATH="$HOME/.local/share/nacar-toolchains/valgrind-3.28.1/bin:$PATH" \
  build/release/tools/gates/nacar-gate instructions . <base-root>
build/release/tools/gates/nacar-gate wall-clock . <base-root>
build/release/tools/gates/nacar-gate benchmark-targets instructions .
```

`instructions` needs `valgrind` on `PATH`. A missing Valgrind is an error
(exit 2), not a pass. Both gates need the release build of both roots.

`benchmark-targets` needs only `budgets/budgets.toml` and exits 0 with the
targets on stdout. It exits 2 for an unknown kind, an unreadable or invalid
budgets file, or a kind with no Linux budget. The workflow builds the head
targets it prints, then the base targets that the base manifest registers.

## Output

The header line of `wall-clock` gives the number of runs and the load average.
Each row has the columns metric, unit, head median, base median, limit and status.
A row for a timing shows the medians with one decimal, and the p-value line
follows it.

## Accepting an intended increase

The instructions gate exits 1 when a count is over its limit. In CI, a pull
request that carries the label `perf-regression-accepted` is accepted for that
exit. The step in `.github/workflows/perf.yml` then prints the comparison,
`::notice::regression accepted by label perf-regression-accepted`, and exits 0.
Every other exit code, including 2 and above, still fails the job, so an error
is never accepted. The gate binary does not change. Only repository writers can
set a label, and the pull request timeline records who added or removed it.
ADR 0033, Decision 9, records the decision.

In CI, a base that does not register a benchmark of the job's kind is not built for
that benchmark. The job prints `::notice::base does not register <bench>`, and the
gate reports the target as pending with exit 0.

## Fixtures

`tests/gates/instructions/<case>/{head,base}` and
`tests/gates/wall-clock/<case>/{head,base}` hold a fake benchmark script and its
data, so the gates are tested without Valgrind and without timing noise:

- `bin/valgrind` in `tests/gates/instructions` is a fake Valgrind. It writes the
  summary given by `instructions.txt` next to the program, or exits with the code
  in `valgrind-exit`.
- `bench/fixture-bench` in each wall-clock case prints one value per run from
  `samples.txt`, next to `unit.txt`, and does nothing else.

Run them with `ctest --test-dir build/release -R "gate-instructions|gate-wall-clock|gate-benchmark-targets"`.

## Not decided

- Linux arm64 instructions are not wired. Valgrind supports Linux arm64, but no
  arm64 runner is in CI.
- Windows and macOS have no deterministic gate.
- The wall-clock gate has limited power on a shared runner. The smallest effect
  it can resolve is about one per-process coefficient of variation (ADR 0033,
  Consequences). A 5 % margin is a design value that a shared runner does not
  reach for most timing metrics. `hit-overlap-skipped-p50-ns` is the exception
  measured so far.
