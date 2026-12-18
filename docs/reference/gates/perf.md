# Perf gate

`nacar-gate perf <root>` runs each benchmark that the build registered and
compares the median of its metrics with the budgets in
`budgets/budgets.toml`. It reads the release build in `<root>/build/release`.
Sources are in `tools/gates/perf-gate.{hxx,cc}`, the process runner is in
`tools/gates/process-linux.cc`, and the metric parser is in
`tools/gates/budget-math.{hxx,cc}`. Its fixtures are the `gate-perf-*` tests in
`tests/gates/CMakeLists.txt`, and its unit tests are in
`tests/unit/tools-budget-math-test.cc`.

The relative gates, `nacar-gate instructions` and `nacar-gate wall-clock`, compare
a head tree with a base tree and are in [regression.md](regression.md). Their
decision is in ADR 0033.

## How a run works

1. CMake writes `build/release/nacar-benchmarks.txt`, one line per registered
   benchmark: the executable path, then `|` and its arguments. The line for a
   benchmark is written by `nacar_benchmark(TARGET [ARGUMENTS ...])` in
   `cmake/nacar-benchmark.cmake`.
2. The gate runs each benchmark 5 times. Each run gets the environment
   `PATH` and `LC_ALL=C`, `VK_DRIVER_FILES` when the caller sets it (the
   render-gpu benchmark needs it, see ADR 0033), and `NACAR_BENCH_METRICS_FILE`
   pointing at a new file under `build/release/gate-perf`.
3. A benchmark writes one line per metric to that file: `name value unit`, with
   the value in full precision. Its stdout is captured and not shown.
4. The gate takes the median of the 5 values of each metric and compares it with
   the limit of its budget.

A benchmark that exits nonzero, a benchmark that is killed by a signal, or a
metric line that is not `name value unit` is an error (exit 2). The message
names the exit status or the signal number. A metric whose unit differs from
its budget is a failing row with status `unit` (exit 1).

The gate waits for each benchmark with `waitid(P_PID, pid, &info, WEXITED)`
(POSIX, [waitid](https://pubs.opengroup.org/onlinepubs/9699919799/functions/waitid.html)),
retrying on `EINTR`. It reads `info.si_code` and `info.si_status` as defined
by POSIX `<signal.h>`
([signal.h](https://pubs.opengroup.org/onlinepubs/9699919799/basedefs/signal.h.html)):
`CLD_EXITED` gives the exit status, `CLD_KILLED` and `CLD_DUMPED` give the
signal number, and any other code is an error that names the code. A budget
whose metric is not reported is a failure. A budget whose target is not
registered is a pending row, not a failure.

The header of the report prints the load average from `/proc/loadavg`, because
timings and peak sizes depend on it. An over-budget line prints it too.

## The budgets file

Each entry is one `[[budget]]` table with `kind = "metric"`:

| Field | Meaning |
|---|---|
| `name` | Unique name, used in messages. |
| `spec` | Where the number comes from. Required. |
| `kind` | `"metric"` for this gate. |
| `target` | Name of the benchmark executable, its file name without the directory. |
| `metric` | Metric name the benchmark writes. |
| `unit` | Unit the benchmark must write (`ns`, `ms`, `bytes`, `count`). |
| `budget` | Non-negative number in `unit`. |
| `margin_percent` | Allowed excess over the budget, in percent. Non-negative. |
| `platforms` | Non-empty array from `"linux"`, `"windows"`, `"macos"`. |

The limit is `budget * (100 + margin_percent) / 100`. A median at or below the
limit passes.

## Budgets and the section 22 rows

Every row of the section 22 table in the performance spec, with its status in
this repository. Desktop column only. The Android and iPhone columns are not
gated by this job.

| Section 22 row | Desktop budget | Status here |
|---|---|---|
| Idle with a visible window | 0 frames, 0 wakeups in 10 min | Measurement harness in place (`nacar-measure`, ADR 0038, `measure.md`). Pending: `idle-wakeups-hello-world` (`linux`, `windows`, `macos`; target `nacar-hello`, metric `idle-wakeups`) and `idle-frames-hello-world` (`linux`, `windows`, `macos`; target `nacar-hello`, metric `idle-frames`). Windows wakeups are presence only (ADR 0038 section 9). |
| Cold start, hello world | <= 120 ms | Measured by `nacar-measure` on Linux, and on Windows under Wine only; macOS is compile-only (ADR 0038). Pending: `cold-start-hello-world` (target `nacar-hello`, metric `cold-start-ms`). |
| RSS, hello world | <= 15 MB (10^6 B, see size.md) | Measured by `nacar-measure` on Linux, and on Windows under Wine only; macOS is compile-only (ADR 0038). Pending: `rss-hello-world` (target `nacar-hello`, metric `peak-rss`, 15 000 000 B). |
| Binary, hello world (core, no plugins) | <= 4 MB | Pending: `size-hello-world` in `size.md`. |
| Cost of a disabled plugin | 0 B | Not measured yet. |
| UI thread per frame, p95 | <= 1 ms | Pending: `frame-ui-p95` (target `nacar-bench-frame`, placeholder name). |
| Scroll of 10k rows, p99 | <= 8.3 ms | Pending: `scroll-10k-p99` (target `nacar-bench-scroll`, placeholder name). |
| Cost per node | <= 96 B | Gated: `hot-bytes-per-node`, 88 B measured, budget 96 B, margin 0. Counts the hot scene record only, see ADR 0024. |
| Allocations per frame, steady state | 0 | Module-level allocation tests in `tests/alloc/CMakeLists.txt`. There is no whole-UI per-frame test yet. |
| Edit `.nac` to visible | <= 200 ms | Not measured yet. |
| Edit C++ to relaunched | <= 5 s | Not measured yet. |
| Visual test, CPU | <= 150 ms | Pending: `visual-test-cpu` (target `nacar-bench-visual`, placeholder name). |
| Energy | <= 1.2x a native app | Not measurable on this host (RAPL, powermetrics, MetricKit, Perfetto). |

The provisional entry is:

| Name | Target and metric | Budget | Margin | Source |
|---|---|---|---|---|
| `scene-peak-rss` | `nacar-bench-scene`, `peak-rss` | 14 090 240 B | 20 % | Provisional, not a section 22 row. The median of 5 runs on the release build, with load average 37 to 60. |

The scene bench reports `peak-rss` from the process high-water mark
(`VmHWM` in `/proc/self/status`). On the release build the gate measured
15 507 456 B, the median of 5 runs at load average about 40, against a limit of
16 908 288 B. The budget itself is unchanged. The scene bench holds the canonical
scene and the nested tree; the hit-test scenes moved to `nacar-bench-hit`, which
measured 14 831 616 B. That bench has no budget, so the gate prints its peak as a
no-budget row. The scene peak is the only provisional budget, because it is stable
under load.

## Margins and why

Section 22 budgets have a margin of 0 %. The number is the contract, so a run
that is over it fails.

The provisional budget uses 20 %. Its value is the median of the gate's own
runs on this host, so the margin absorbs toolchain drift and small code changes.

Absolute timing budgets for the scene benchmarks (`colour-update-ns`,
`move-subtree-update-ns`, `hit-tests-10k-ns`) are not in the budgets file. Their
relative wall-clock budgets (`scene-*-wall`, and `hit-overlap-skipped-wall` for
`nacar-bench-hit`) are checked by `nacar-gate wall-clock` (regression.md). The same benchmark gave `hit-tests-10k-ns` of 2.0e9 to 4.6e9 ns on quiet runs and
1.0e10 ns in the run that collected the medians, with load average 37 to 60. A
budget set from that run would encode the machine load, not the code, so the
timings wait for a quiet runner. The reactive benchmark (`nacar-test-runtime-reactive`
with its `[.bench]` tag) reports its metrics as rows with no budget, for the same reason.

Timings are sensitive to load. Run the gate on a quiet machine, and read the
load average in the header before trusting a timing.

## Adding a benchmark

1. Write the benchmark executable. Its metrics go through
   `writeBenchMetrics` in `tests/support/bench-metrics.hxx`, which appends
   `name value unit` lines to `NACAR_BENCH_METRICS_FILE` and does nothing when
   the variable is unset, so the human output stays the same.
2. Register it in its `CMakeLists.txt` with
   `nacar_benchmark(<target> [ARGUMENTS ...])`. Arguments go to the executable
   on every run. `tests/bench/CMakeLists.txt` and
   `tests/unit/CMakeLists.txt` are the examples.
3. Add a `[[budget]]` with `kind = "metric"`, the target name, the metric name,
   its unit, the budget, a margin and `platforms = ["linux"]`.
4. Run `build/release/tools/gates/nacar-gate perf .` and check the row.

A budget whose target is not registered stays pending until the benchmark is
added.

## Not decided

- Windows and macOS timings are not measured in CI. The gate prints that
  timings are measured on Linux only on those hosts, and exits 0.
- The CI job runs on a shared runner, which is noisy. No absolute timing budget
  is added for it. The relative comparison against the base is the nightly
  `nacar-gate wall-clock`, which has limited power on this runner (ADR 0033).
- `nacar-hello`, `nacar-bench-frame`, `nacar-bench-scroll` and
  `nacar-bench-visual` do not exist yet. Their names are placeholders and may
  change when the benchmarks are written.
- The cold start measurement method (process start to first frame, and how
  the frame is detected) is not chosen.
- The Yoga per-node budget is not set. ADR 0024 measures Yoga separately, and
  the scene bench reports `yoga-node-bytes` for that.
- The capacity decision for the scene (ADR 0024) is open.
- Idle wakeups, disabled-plugin cost and the two edit latencies are not
  measured by any benchmark yet.
