# Measurement harness

`nacar-measure` starts a program, reads its report over a pipe or handle, and
prints the metrics that the section 22 rows need: `cold-start-ms`,
`peak-rss`, `idle-wakeups` and `idle-frames`. Sources are in `tools/measure`.
The decision and the measured tolerances are in
`docs/decisions/0038-process-measurement-harness.md`. The probe program that
the tests use is in `tests/measure`, and its tests are `nacar-test-measure-run`
and `nacar-test-tools-measure`.

## Usage

```
nacar-measure --idle-seconds N [--timeout-seconds T] -- <program> [args...]
```

- `--idle-seconds N` is required, 1 to 86400. The CI run uses 10, and the
  release check uses 600.
- `--timeout-seconds T` is optional, 1 to 86400, default 30.
- Exit status 0: every metric line was printed to stdout. Exit status 2: usage
  error, or the measurement failed. A failed measurement prints no metric.
- Stderr carries the error, or a note when a metric is pending on this
  platform (Windows idle wakeups where the run-time check fails, as under Wine).

Output format is the perf gate's: `name value unit`, one line per metric.

```
cold-start-ms 301.84 ms
peak-rss 4091904 bytes
idle-wakeups 20 count
idle-frames 20 count
```

## Protocol

The harness passes the report channel in `NACAR_MEASURE_FD`.

- POSIX: the child gets the write end as descriptor 3, and
  `NACAR_MEASURE_FD=3`. The harness sends SIGTERM to ask for a quit.
- Windows: `NACAR_MEASURE_FD` holds the write handle value, and
  `NACAR_MEASURE_QUIT` holds an inherited manual-reset event. The harness sets
  the event to ask for a quit.

The app writes these records, each on one line ending in `\n`:

| Record | When |
|---|---|
| `first-frame <n>` | once, after the first frame is presented; `n >= 1` |
| `frames <n>` | once, after a quit request, before it exits with status 0 |

With `NACAR_MEASURE_FD` unset, the app does nothing. The parser accepts only
digits, with no sign, no leading zero, and at most 20 digits.

The probe (`tests/measure/measure-probe`) can also be told to misbehave for the
tests: `--delay-ms`, `--allocate-bytes`, `--wake-every-ms`, `--never-first-frame`,
`--exit-before-first-frame`, `--abort-after-first-frame`,
`--skip-frames-record`, `--malformed-record`, `--ignore-quit`, `--abort-on-quit`, `--exit-status N`.

## Metrics

| Metric | Unit | Window |
|---|---|---|
| `cold-start-ms` | ms | spawn to `first-frame` |
| `peak-rss` | bytes (SI) | high-water mark read after the idle window and before the quit request, see below |
| `idle-wakeups` | count (Windows: 0 or 1, presence only) | the idle window |
| `idle-frames` | count | `first-frame` to exit |

The idle window starts 100 ms after `first-frame`, to let the program settle.
`idle-frames` covers the settle, the window and the quit.

## Per-platform counters

| Platform | Peak RSS | Idle wakeups |
|---|---|---|
| Linux | `VmHWM` in `/proc/<pid>/status`, read live before the quit request, kB times 1024 | Sum of voluntary and nonvoluntary context switches of every task in `/proc/<pid>/task/<tid>/status`, as a delta |
| macOS | `proc_pid_rusage` `RUSAGE_INFO_V4` `ri_lifetime_max_phys_footprint`, read on the zombie | `ri_pkg_idle_wkups + ri_interrupt_wkups`, as a delta. Compile-only here. |
| Windows | `PeakWorkingSetSize` (`GetProcessMemoryInfo`), read live before the quit request | `QueryProcessCycleTime` on the child, as a delta; 0 or 1 (presence). Pending where the run-time check fails, as under Wine (ADR 0038 section 9) |

Android is not supported. The harness and its tests are added to the build only
for `linux`, `windows` and `macos`.

## Run it locally

Linux:

```
cmake --build build/debug --target nacar-measure nacar-measure-probe nacar-test-measure-run nacar-test-tools-measure
build/debug/tools/measure/nacar-measure --idle-seconds 2 -- build/debug/tests/measure/nacar-measure-probe --wake-every-ms 100
build/debug/tests/measure/nacar-test-measure-run
build/debug/tests/unit/nacar-test-tools-measure
```

Windows, under Wine, with a private prefix:

```
W=$HOME/.local/share/nacar-toolchains/wine-11.23-amd64-wow64/bin
export WINEPREFIX=<scratch>/wineprefix WINEDEBUG=-all
$W/wine wineboot --init; $W/wineserver -w
$W/wine build/mingw-x86_64-debug/bin/nacar-measure.exe --idle-seconds 2 -- build/mingw-x86_64-debug/bin/nacar-measure-probe.exe
$W/wine build/mingw-x86_64-debug/bin/nacar-test-measure-run.exe
$W/wineserver -k
```

Run the measurement on a quiet machine when you need a number to compare. The
tests take their tolerances from the measurements in ADR 0038, and they pass on
a loaded host, but a single figure from a loaded host is noisy.
