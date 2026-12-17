# 0038. Process measurement harness: cold start, peak RSS and idle rows

Status: Proposed, 2026-12-17 (implementer). Only the owner accepts this record.

## Context

Section 22 of the proposal sets desktop budgets for a hello world app: cold
start at most 120 ms, peak RSS at most 15 MB (10^6 B, see `size.md`), and an
idle row of 0 frames and 0 wakeups in 10 minutes with a visible window. Before
this record no code measured any of them. The budgets `rss-hello-world` and
`cold-start-hello-world` were Linux only, `idle` had no row, and nothing said
where a cold start begins or ends.

The perf gate (`docs/reference/gates/perf.md`) runs benchmarks from a manifest
and compares their metric lines with budgets. A process measurement has a
different shape: the program under test is an app, not a benchmark, and the
numbers come from the operating system, not from the program. The harness is
`nacar-measure` (`tools/measure`). It spawns the program, reads a small report
over an inherited pipe or handle, and prints metric lines in the perf gate's
format (`name value unit`). The hello world app does not exist yet, so this
record defines the protocol that the app will implement, and the tests use a
probe program (`tests/measure`) that speaks the same protocol.

## Decision

### 1. Protocol

The harness passes the report channel in the environment variable
`NACAR_MEASURE_FD`:

- POSIX: the read end stays in the harness. The child receives the write end
  as descriptor 3, and `NACAR_MEASURE_FD=3`. The spawn file actions close the
  read end in the child, open `/dev/null` as standard input, send standard
  error to standard output, and duplicate the write end onto descriptor 3
  (closing the original write end when it is not 3). The parent closes its
  copy of the write end after `posix_spawnp`. Each child gets its own pipe, so
  no other child inherits it. The harness does not change descriptor flags
  with `fcntl`, which is a C variadic function that the repo's tidy setup
  flags (`cppcoreguidelines-pro-type-vararg`).
- Windows: the write handle is inherited, its value is in `NACAR_MEASURE_FD`.
  The quit event is inherited too, its value is in `NACAR_MEASURE_QUIT`.

The app writes ASCII records, each ending in `\n`:

| Record | When | Rule |
|---|---|---|
| `first-frame <n>` | once, after the first frame is presented | `n` is the number of frames presented so far, `n >= 1`. |
| `frames <n>` | once, at exit, after the quit request | `n` is the number of frames presented in total; `n` is at least the `first-frame` count. |

The parser accepts digits only, with no sign, no spaces inside the number, no
leading zero, and at most 20 digits. Any other line is `RECORD_MALFORMED`, and
a record that repeats or arrives out of order is `RECORD_ORDER`.

With `NACAR_MEASURE_FD` unset the app does nothing. The cost outside
measurement is one `getenv` at startup, and no record is written.

### 2. Cold start

Cold start is the time from just before the harness spawns the program to the
moment the harness receives `first-frame`. The harness takes the start with
`std::chrono::steady_clock` before `posix_spawnp` or `CreateProcessW`, and the
end when the reader thread timestamps the record. Metric: `cold-start-ms`, in
milliseconds.

It includes the process start-up and the app's own work until the first frame
is presented, which is what a user waits for. It does not include the harness's
own parsing.

### 3. Peak RSS

Metric: `peak-rss`, in bytes. The unit is SI bytes, so a 15 MB budget is
15 000 000 B, as `size.md` defines it (10^6, not 2^20).

- Linux: `VmHWM` in `/proc/<pid>/status`, read live after the idle window and
  before the quit request. `proc_pid_status(5)` describes it as "Peak resident
  set size ("high water mark")" with the unit kB, and adds "This value is
  inaccurate; see /proc/pid/statm above." The harness multiplies by 1024 and
  treats zero as an error. The growth runs in the tolerance table below are the
  measured check on this caveat. A peak reached only after the read, during the
  quit path, is not counted, which is the same limit as Windows. An earlier
  design read `ru_maxrss` from `wait4` at reap; it was replaced (see
  Alternatives).
- macOS: `proc_pid_rusage(pid, RUSAGE_INFO_V4)` field
  `ri_lifetime_max_phys_footprint`, read on the zombie after
  `waitid(P_PID, pid, WEXITED | WNOWAIT)` and before `waitpid`. `libproc.h`
  states that `proc_pid_rusage` works for a live process or a zombie. The
  harness uses the footprint, not `ru_maxrss`, because the unit of `ru_maxrss`
  is disputed between sources. The XNU header that declares
  `ri_lifetime_max_phys_footprint` does not state its unit, so the byte unit is
  an assumption (same as `ri_phys_footprint` in that struct), and it is not
  verified on macOS hardware.
- Windows: `GetProcessMemoryInfo`, field `PeakWorkingSetSize`, read while the
  process is alive, after the idle window and before the quit request. See
  section 9 for why the read cannot wait for exit.

### 4. Idle wakeups

The idle window `W` starts after a settle period and lasts `--idle-seconds`
seconds. The CI run uses 10 s and the release check uses 600 s. The CLI has no
default, so the caller always says which.

- Linux: sum of `voluntary_ctxt_switches + nonvoluntary_ctxt_switches` over
  every task in `/proc/<pid>/task/<tid>/status`, sampled at the start and the
  end of the window. The delta is taken per tid. A tid that appears only in the
  second sample counts in full. A tid that exited during the window is not
  counted, so the figure can undercount in that case. The cross-check is
  `/proc/<pid>/task/<tid>/schedstat`, whose third field is the timeslice count.
  On a probe that woke 20 times in 2 s, both counters moved by 20 (one task).
- macOS: `ri_pkg_idle_wkups + ri_interrupt_wkups` from
  `RUSAGE_INFO_V4`, delta over the window. These are the counters behind the
  "Idle Wake Ups" column of Activity Monitor. Not run on macOS (see section 8).
- Windows: pending. Section 9 gives the reasons.

Metric: `idle-wakeups`, unit `count`.

### 5. Idle frames

Metric: `idle-frames` = `frames(exit) - frames(first-frame)`, unit `count`.
This covers the whole span from the `first-frame` record to exit: the settle,
the window, and the quit. It is stricter than the window alone, because any
frame presented after the window and before exit counts against the budget.

### 6. Settle period

The window does not start at the `first-frame` record. The harness waits 100 ms
after the record (constant `SETTLE`), then takes the first wakeup sample.
Measured on Linux with a probe that never wakes, 1 s windows:

- settle 0: 2 of 40 runs showed one stray wakeup, right after the probe wrote
  `first-frame` (its own transition to sleep, or a preemption);
- settle 100 ms: 0 of 40 runs showed a wakeup, and 40 more runs with a 64 MiB
  allocation also showed none.

The budget row is 0 wakeups, so a stray wakeup from the harness's own timing
would fail the gate. The settle is a judgment call, and it is listed under
"open" below.

### 7. Quit, timeouts, crash and missing records

- The harness asks for a quit with SIGTERM (POSIX) or by signalling the
  inherited quit event (Windows). The app must exit with status 0 after it
  writes `frames`.
- `--timeout-seconds T` (default 30) bounds the wait for `first-frame` from
  spawn, and separately the wait for exit after the quit request.
- Timeout before `first-frame`: `FIRST_FRAME_TIMEOUT`. Exit before
  `first-frame`: `FIRST_FRAME_MISSING`. Exit during the idle window (a crash, or
  an abort): `CHILD_EXITED_EARLY`. Timeout after the quit request:
  `QUIT_TIMEOUT`. Exit without a `frames` record: `FRAMES_MISSING`. A record that
  is not in the protocol: `RECORD_MALFORMED`. A `frames` count below the
  `first-frame` count: `FRAMES_DECREASED`.
- A signal exit before the `frames` record is `CHILD_EXITED_EARLY`, also when
  the report pipe reports the end only after the idle window. A process that
  aborts can hold its descriptors open while it writes a core dump, so the end
  can arrive late. Before this rule, 10 of 150 CLI runs of an abort after
  `first-frame` reported `FRAMES_MISSING`; after it, 0 of 150 did, and the
  crash test passed 200 of 200 repeats. Windows has no signals, so the same case
  there is `FRAMES_MISSING`; the abort-on-quit test expects that on Windows.
- On any of these, the harness kills the child (SIGKILL, or
  `TerminateProcess`), prints no metric, and exits with status 2. A child that
  exits with a nonzero status or a signal is `CHILD_FAILED`, which is also
  status 2 with no metric. Usage errors are status 2 as well. Status 0 means
  that every metric line was printed.

### 8. Platforms

The harness is desktop only. Its CMake targets are added only when
`NACAR_PLATFORM` is `linux`, `windows` or `macos`, in `tools/CMakeLists.txt`
and `tests/CMakeLists.txt`. Android does not get the harness, its probe, or
the measure tests. The `tools/measure` sources are not in the Android build.
Linux and Windows were built and tested here. macOS is compile-only in this
environment and will run in the macOS CI job; the Apple calls are the ones
listed in section 3 and 4.

### 9. Windows

Decided:

- Quit by event. The harness creates a manual-reset event, makes it
  inheritable, and passes its handle in `NACAR_MEASURE_QUIT`. The probe waits on
  it with `WaitForSingleObject`. Sources: `CreateEventW` and `SetEvent` on
  learn.microsoft.com (Windows API). The alternative, a console control event,
  needs a console and is not delivered to a process with no console.
- Only the handles the child needs are inherited. The harness uses
  `PROC_THREAD_ATTRIBUTE_HANDLE_LIST`, which requires `bInheritHandles = TRUE`
  and inheritable handles, and needs Windows Vista or later. Stdin is `NUL`.
- Peak RSS is read live. The Microsoft page for `GetProcessMemoryInfo` says the
  handle "must have the PROCESS_QUERY_INFORMATION or
  PROCESS_QUERY_LIMITED_INFORMATION access right". It says nothing about
  reading a process after it has exited. `PROCESS_MEMORY_COUNTERS` documents
  `PeakWorkingSetSize` as "The peak working set size, in bytes." The harness
  reads it before the quit request. A zero value is an error, not a 0 B
  measurement. Under Wine a read after exit returned 0, which is why the read
  moved. The read is a high-water mark, so it covers everything up to the
  sample, including start-up. Memory allocated only during the quit path is not
  covered.
- Idle wakeups: pending. Reasons:
  - `NtQuerySystemInformation(SystemProcessInformation)` is the source of
    per-thread data, and its page says: "The NtQuerySystemInformation function
    and the structures that it returns are internal to the operating system and
    subject to change from one release of Windows to another." The
    `SYSTEM_THREAD_INFORMATION` structure it documents has no context-switch
    member. The same page advises `SystemBasicProcessInformation` where
    possible, "eliminating processor wakes". So a per-thread context-switch count
    would have to come from an undocumented layout. Source:
    https://learn.microsoft.com/en-us/windows/win32/api/winternl/nf-winternl-ntquerysysteminformation
  - PDH `\Thread(*)\Context Switches/sec`: the counter is documented on
    previous-versions WMI pages (`Win32_PerfRawData_PerfProc_Thread`), and the
    current Thread performance object page returned 404 when fetched. The mapping
    from PDH instance names (`<process>/<thread>`) to a PID and TID was not
    confirmed in any page read here, and Wine's PDH support was not tested.
    Source: https://learn.microsoft.com/en-us/previous-versions/aa394325(v=vs.85)
  - ETW context-switch events (`CSwitch`) need a session. `StartTraceW` says
    that only "users with administrative privileges, users in the Performance
    Log Users group, and services running as LocalSystem, LocalService,
    NetworkService can control event tracing sessions", and that "only users
    with administrative privileges and services running as LocalSystem can
    control an NT Kernel Logger session". The CI runner is not assumed to be
    elevated, so ETW is rejected. Source:
    https://learn.microsoft.com/en-us/windows/win32/api/evntrace/nf-evntrace-starttracew
  The Windows CLI prints `idle-wakeups is pending on this platform` on stderr,
  and the `idle-wakeups` line is absent. The budget row `idle-wakeups-hello-world`
  lists only `linux` and `macos`. The idle frames row lists Windows, because
  frames do not need a counter.

### 10. Budget rows

`budgets/budgets.toml` gets two rows, budget 0 each: `idle-wakeups-hello-world`
(`metric = "idle-wakeups"`, unit `count`, platforms `linux`, `macos`) and
`idle-frames-hello-world` (`metric = "idle-frames"`, unit `count`, platforms
`linux`, `windows`, `macos`). Both target `nacar-hello`, which does not exist yet,
so the perf gate prints them as `pending`. `rss-hello-world` and
`cold-start-hello-world` now list `linux`, `windows`, `macos`.

## Consequences

- The harness and the probe can be built and tested without the hello world
  app. The gate for the app is wired later, when `nacar-hello` is a registered
  benchmark. Until then, the perf gate shows these rows as pending.
- The tests use the probe to prove the tolerances below. The tolerances are
  measured on this host, which is shared with other sessions (load average about
  20 at the time of the last runs, higher earlier). A CI runner will have its own spread, and the
  tolerances must be measured there before the rows are enforced.
- Windows idle wakeups are not measured. The row is `linux`, `macos` only, so
  the gate cannot see a Windows idle regression until a counter is found.
- Tidy: `tools/measure/.clang-tidy` and `tests/measure/.clang-tidy` set
  `misc-include-cleaner.IgnoreHeaders` for three POSIX headers, in two places. `stdlib.h` is
  ignored in `tools/measure` because glibc declares `WIFEXITED` there; the gate
  directory `tools/gates` has the same entry for the same reason. `signal.h` is
  ignored in `tools/measure`, because `kill` and `SIGKILL` need the C header
  while `modernize-deprecated-headers` asks for `<csignal>`. `sys/poll.h` is
  ignored in `tests/measure` for `poll`. The root config is unchanged. These are
  directory-scoped and reversible in one line each; the owner decides whether
  to keep them.

## Measured tolerances

All numbers are from the probe (`tests/measure/measure-probe`), through
`nacar-measure` or the tests. Counts are per run.

| Constant | Value | Platform | Evidence |
|---|---|---|---|
| `COLD_START_TOLERANCE_MS` | 50 ms | Linux | Cold start minus a 300 ms delay: 2.04 to 10.48 ms in 20 runs. The worst no-delay sample was 26.9 ms, during a load spike. |
| `COLD_START_TOLERANCE_MS` | 150 ms | Windows (Wine) | Cold start minus 300 ms: 36.05 to 87.21 ms in 20 CLI runs, median 56.47 ms. One test run gave 109.6 ms. Wine process creation is not native Windows, so this value is a Wine measurement. |
| `RSS_NOISE_BYTES` | 2 500 000 B | Linux and Wine | Growth = peak with a 64 MiB allocation minus peak without it, against 64 MiB. Current design (`VmHWM` on Linux, live read on Wine), 10 + 10 runs each: Linux deviation -0.03 to +0.11 MB, baseline 3.85 to 3.95 MB; Wine deviation -2.07 to +0.02 MB, baseline 11.11 to 13.21 MB. Earlier runs: Linux with the `wait4` design -0.19 to -0.59 MB; Wine with the same live read -2.08 to +2.18 MB. |
| `WAKE_TOLERANCE` | 1 | Linux | Wakeups from a probe that wakes every 100 ms for 2 s. The lower bound is `expected - 1`. |
| `WAKE_EXCESS_MAX` | 2 | Linux | Wakeups: 19 (25 runs), 20 (4), 21 (1) in 30 CLI runs. One test run under load counted 22. The excess comes from nonvoluntary switches (preemption), which the sum includes by design. |
| `FRAME_EXCESS_MAX` | 2 | Linux and Wine | Idle frames over a 2 s window with a 100 ms probe: 20 (29 runs) and 21 (1) in 30 CLI runs. The span from first-frame to exit is longer than the window. |
| Never-wake allowance | 0 | Linux | 0 idle wakeups and 0 idle frames in 30 CLI runs, and in 80 earlier runs after the settle was added (1 s and 2 s windows). No wakeup forced by the OS was seen. |

Wine 11.23 was the only Windows runtime available. Native Windows figures are
not known.

## Open

- Windows idle wakeups are pending (section 9). A candidate would need a
  documented per-thread counter that works without elevation.
- The 100 ms settle is a judgment call, based on two Linux experiments.
- The byte unit of `ri_lifetime_max_phys_footprint` is not verified, and the
  macOS code has not run.
- `nacar-measure` is not yet wired into the perf gate. The gate runs only
  registered benchmarks.
- The section 22 idle row is `0 frames in 10 min`. The CI run uses 10 s and the
  release run uses 600 s. The probe data above covers 1 s and 2 s windows only;
  no 10 s or 600 s run was made here.

## Alternatives

- `wait4` with `ru_maxrss` for Linux peak RSS: the kernel holds the value until
  the child is reaped, so it also covers the quit path, and it is the exact one
  of the two. Rejected for this revision. glibc declares `ru_maxrss` inside an
  anonymous union (`bits/types/struct_rusage.h`), and the repo's tidy setup
  enables `cppcoreguidelines-pro-type-union-access`. One live sampler also
  serves Linux and Windows. The cost is the documented inaccuracy of `VmHWM`,
  which the tolerance table measures.
- `ru_maxrss` on macOS: its unit is disputed. Rejected in favour of the footprint.
- Quit by a console control event on Windows: needs a console. Rejected.
- Quit by `TerminateProcess` on Windows: kills the app without a chance to write
  `frames`, so the idle frames cannot be counted. Rejected.
- ETW for idle wakeups on Windows: needs elevation. Rejected for CI.
- Sampling the Windows peak in a thread during the run: adds a second thread
  to the harness, and a single read before the quit already gives the
  high-water mark. Rejected.

## Sources

- Linux, `getrusage(2)` and `wait4(2)`: https://man7.org/linux/man-pages/man2/getrusage.2.html and https://man7.org/linux/man-pages/man2/wait4.2.html
- Linux, `proc_pid_status(5)` for `/proc/<pid>/status` (`VmHWM`, unit kB, and the "inaccurate" note): https://man7.org/linux/man-pages/man5/proc_pid_status.5.html (fetched for this revision).
- Linux, `proc(5)` for `/proc/<pid>/task/<tid>/status` and `schedstat`: https://man7.org/linux/man-pages/man5/proc.5.html and https://www.kernel.org/doc/html/latest/filesystems/proc.html
- glibc, installed header `bits/types/struct_rusage.h` (the anonymous union around `ru_maxrss`), read from the local system headers.
- POSIX, `dup2`, `waitid` (`WNOWAIT`): https://pubs.opengroup.org/onlinepubs/9799919799/functions/dup2.html and https://pubs.opengroup.org/onlinepubs/9799919799/functions/waitid.html
- macOS, XNU `bsd/sys/resource.h` (`RUSAGE_INFO_V4`, `ri_pkg_idle_wkups`, `ri_interrupt_wkups`, `ri_lifetime_max_phys_footprint`): https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/resource.h
- macOS, `libproc.h` (`proc_pid_rusage` on a live process or a zombie): the wording was recorded during research and was not fetched again for this record. The Apple developer documentation was not fetched.
- Windows, `GetProcessMemoryInfo`: https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-getprocessmemoryinfo
- Windows, `PROCESS_MEMORY_COUNTERS`: https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters
- Windows, `NtQuerySystemInformation`: https://learn.microsoft.com/en-us/windows/win32/api/winternl/nf-winternl-ntquerysysteminformation
- Windows, PDH Thread counters (WMI previous-versions page): https://learn.microsoft.com/en-us/previous-versions/aa394325(v=vs.85)
- Windows, `StartTraceW`: https://learn.microsoft.com/en-us/windows/win32/api/evntrace/nf-evntrace-starttracew
- Windows, ETW overview: https://learn.microsoft.com/en-us/windows/win32/etw/about-event-tracing
