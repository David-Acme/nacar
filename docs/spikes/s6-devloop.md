# S6: development loop

Spike S6 of the nacar proposal (sections 20, 21, 22 and the F0 row of section 26). Code: `spikes/s6-devloop/`. Decision draft: `docs/decisions/0012-development-loop.md` (Status: Proposed).

## Question

Can nacar meet the development-loop budgets on desktop: a C++ edit followed by a relaunch in at most 5 s, and a `.nac` edit visible in at most 200 ms? What build setup and runtime architecture get there?

## Answer

- **C++ edit to relaunch.** A one-line edit in a `.cc` file rebuilds and relaunches the test binary in 2.8 to 3.8 s median across the variants that build (5 runs, interleaved, machine at load 15 to 23). A one-line edit in a test file takes 2.4 to 4.8 s in every variant except the baseline, which takes 5.9 s. A one-line edit in the widely included header `include/nacar/base/error/result.hxx` recompiles 6 TUs of one test binary and takes 7.0 to 13.4 s in every variant, so it misses the 5 s budget. Header hygiene (section 2) is therefore a precondition.
- **Best Linux setting measured.** Precompiled headers for the test targets (header edit 7.0 s against 12.6 s baseline; test edit 2.4 s against 5.9 s). mold or lld for linking (`.cc` edit 2.8 to 3.1 s against 3.3 s). Unity does not compile the test targets, and the library-only variant is slower than baseline on the `.cc` edit. Split DWARF made the `.cc` and header edits slower here and is not recommended by this evidence.
- **`.nac` edit to visible.** Notification takes 17 µs median for an in-place save and 153 µs for an atomic rename save (median p99 0.41 ms), Linux only. Moving a 100 KB message takes 13 µs through shared memory and 51 µs through a Unix socket. The 200 ms budget is therefore spent on parse and compile (owned by S3, not built here) and on the first frame (not measurable headless). Transport is not the constraint.
- **Runtime architecture.** Recommend (c): `.nac` bytecode reloaded in process with state preserved. C++ edits relaunch with a state snapshot (a). Defer (b), reloading user C++ as a shared library: it needs a stable ABI, a state-migration design and platform permissions that are not decided, and it is not needed to meet the budgets here. Details in ADR 0012.

## Machine and versions

| Item | Value |
|---|---|
| CPU | AMD Ryzen 7 5825U with Radeon Graphics, 8 cores, 16 threads, max 4547.9 MHz, L3 16 MiB (`lscpu`) |
| Memory | 30 GB (`free -g`) |
| GPU | AMD Radeon Graphics (RADV RENOIR), Mesa 26.2.7-arch1.1, Vulkan 1.4.354 (`env -u DISPLAY -u WAYLAND_DISPLAY vulkaninfo --summary`) |
| Kernel | Linux 6.18.63-2-lts, x86_64 |
| Compilers | gcc 16.2.1 (GCC) 20260810; clang 23.1.5 |
| Linkers | mold 3.0.0; LLD 23.1.5; GNU ld (default) |
| Build | ninja 1.13.2; cmake 3.31.6; ccache 4.14.1; conan 2.30.0 |
| Conan packages | tl-expected 1.2.0, fmt 12.2.1, utf8proc 2.12.0, fast_float 8.4.0, catch2 3.16.1 (from the repository and the spike `conanfile.txt`) |
| Tree measured | commit `25d64f6` (branch `spike-s6-devloop`), exported with `git archive HEAD`. The harness commits `a6c71d6` and `234e84d` change no file under `src/`, `include/`, `tests/` or `cmake/` |

ccache: the owner's configuration (`~/.config/ccache/ccache.conf`: `sloppiness = include_file_ctime, include_file_mtime, time_macros`, `max_size = 15G`) is used through `CCACHE_CONFIGPATH`. `CCACHE_DIR` is set per variant (`build/scratch-s6/ccache-<variant>`), so the numbers do not depend on other agents' cache contents. `CCACHE_CONFIGPATH=$HOME/.config/ccache/ccache.conf CCACHE_DIR=<dir> ccache -p` shows the configured sloppiness and `max_size = 15.0 GB` under that override.

Conan: the profile is an explicit file, `build/scratch-s6/profile-gcc16-debug`:

```
[settings]
arch=x86_64
build_type=Debug
compiler=gcc
compiler.cppstd=20
compiler.libcxx=libstdc++11
compiler.version=16
os=Linux
```

Disclosure: an early `conan profile detect --force` overwrote `~/.conan2/profiles/default`. Its previous content was not recovered. No measurement uses that file.

Load: the machine is shared with other agents. The 1-minute load average was 14.9 to 23.4 (median 17.8) during the interleaved rounds (`loadavg_before` in `results/interleaved.jsonl`) and 9 to 50 during the earlier sequential runs. This is the main limit of every wall-clock number below. CPU time of the build children (`cpu_s`, from `RUSAGE_CHILDREN`) is reported next to wall time because it moves less with load.

Execution: the measurement commands below were run with `DISPLAY` and `WAYLAND_DISPLAY` unset, but without the `~/.local/bin/nacar-capped` wrapper that the owner's rules require for builds. That is a deviation. The timing numbers are not expected to change under the wrapper, but the 20 GB slice was not enforced during these runs. Rerun under the wrapper before relying on the memory behaviour.

## 1. C++ edit to relaunch

### Method

- Target: `nacar-test-base-money`, the Catch2 test binary of the base money module. Three edits, each one appended line, one per run:
  - `cc`: `src/base/money/money.cc` (library TU).
  - `header`: `include/nacar/base/error/result.hxx`, included through `money.hxx` by the library and the test TUs; 6 TUs recompile.
  - `test`: `tests/unit/base-money-arithmetic-test.cc` (one test TU).
- Each run writes `static_assert(true, "s6-<loc>-<n>");`, replacing the previous run's marker line, so every edited TU is a ccache miss. The counters show no ccache hit in any measured incremental run.
- `loop_ms` (in the `.jsonl` records): the marker edit, then `ninja -j 2 nacar-test-base-money` (this includes the Catch2 POST_BUILD discovery), then one smoke test, `nacar-test-base-money "Money parse and format handle a single minor unit"`. The smoke test stands in for relaunch: there is no app yet, so this measures process start and one test, not an app start.
- `suite_ms`, recorded separately: the full suite (93 `TEST_CASE` macros in `tests/unit/base-money-*-test.cc`, including seeded loops). Medians are 0.8 to 1.1 s in the interleaved run and 0.6 to 2.8 s in the sequential runs; return code 0 in every run.
- Build: Debug, gcc 16, the repository's warnings and hardening flags, `CMAKE_CXX_COMPILER_LAUNCHER=ccache`, `-j 2`. The repository presets point their toolchain file at the shared `build/conan-debug`, so the spike configures its own build directory with the same cache variables and its own Conan output (`build/conan-s6-debug`).
- Statistic: median of 5 runs, range (min..max) in brackets where shown. Each variant has its own tree copy (`build/scratch-s6/tree-<variant>`), build directory and ccache directory.

### Variants

| Variant | Change relative to baseline |
|---|---|
| baseline | none |
| mold | `-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=mold -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=mold` |
| lld | same with `-fuse-ld=lld` |
| pch | `target_precompile_headers` added to `nacar_module` (standard headers) and `nacar_unit_test` (standard headers and `<catch2/catch_test_macros.hpp>`), in the tree copy only |
| unity | `-DCMAKE_UNITY_BUILD=ON` on all targets: does not build (section 1.3) |
| unity-lib | unity on library targets only, tests unchanged |
| splitdwarf | `-gsplit-dwarf` in `CMAKE_CXX_FLAGS` and `CMAKE_C_FLAGS` |
| mold-splitdwarf | mold and split DWARF together |

### 1.1 Interleaved measurement (primary result)

Command: `python3 spikes/s6-devloop/interleave_bench.py`, after the per-variant trees and builds of section 1.2 exist. Each of 5 rounds ran every variant once per edit location, so every variant sampled the same load window. Raw rows: `spikes/s6-devloop/results/interleaved.jsonl` (105 records). Summary lines as printed (`spikes/s6-devloop/results/summaries.txt`, section `== interleaved`):

```
baseline         cc      loop_ms median    3320.2 [min    3185.1 max    3625.3] | cpu_s median   3.21 [min   3.03 max   3.47] | suite_ms median   950.8 rc [0] | n=5
baseline         header  loop_ms median   12618.6 [min   12191.3 max   14955.7] | cpu_s median  21.13 [min  19.42 max  23.18] | suite_ms median  1050.1 rc [0] | n=5
baseline         test    loop_ms median    5883.9 [min    3777.7 max    8353.5] | cpu_s median   4.85 [min   3.65 max   5.01] | suite_ms median  1030.8 rc [0] | n=5
mold             cc      loop_ms median    3087.6 [min    2750.6 max    6369.5] | cpu_s median   2.74 [min   2.53 max   3.37] | suite_ms median   832.4 rc [0] | n=5
mold             header  loop_ms median   10953.7 [min   10232.6 max   19259.1] | cpu_s median  19.78 [min  18.40 max  22.99] | suite_ms median   954.7 rc [0] | n=5
mold             test    loop_ms median    3585.0 [min    2945.4 max    4368.7] | cpu_s median   3.37 [min   2.76 max   4.13] | suite_ms median   930.3 rc [0] | n=5
lld              cc      loop_ms median    2786.5 [min    2149.6 max    3002.1] | cpu_s median   2.75 [min   2.20 max   3.04] | suite_ms median   974.8 rc [0] | n=5
lld              header  loop_ms median   10761.7 [min   10305.2 max   11365.1] | cpu_s median  19.88 [min  17.77 max  20.61] | suite_ms median   962.5 rc [0] | n=5
lld              test    loop_ms median    3417.6 [min    3125.0 max    4023.1] | cpu_s median   3.48 [min   3.19 max   3.96] | suite_ms median   927.1 rc [0] | n=5
pch              cc      loop_ms median    3029.5 [min    2921.0 max    3425.6] | cpu_s median   2.87 [min   2.69 max   3.05] | suite_ms median   980.0 rc [0] | n=5
pch              header  loop_ms median    7049.3 [min    6965.6 max    8812.8] | cpu_s median  11.66 [min  11.19 max  12.81] | suite_ms median   868.3 rc [0] | n=5
pch              test    loop_ms median    2439.8 [min    2352.0 max    2934.4] | cpu_s median   2.34 [min   2.25 max   2.58] | suite_ms median   981.5 rc [0] | n=5
splitdwarf       cc      loop_ms median    3795.3 [min    3463.9 max    4144.3] | cpu_s median   3.59 [min   3.20 max   3.82] | suite_ms median   957.6 rc [0] | n=5
splitdwarf       header  loop_ms median   13384.7 [min   11166.8 max   13799.9] | cpu_s median  22.07 [min  19.92 max  22.83] | suite_ms median  1068.5 rc [0] | n=5
splitdwarf       test    loop_ms median    4751.3 [min    4185.7 max    6137.1] | cpu_s median   4.52 [min   3.98 max   5.06] | suite_ms median  1018.8 rc [0] | n=5
mold-splitdwarf  cc      loop_ms median    2994.0 [min    2914.7 max    4218.8] | cpu_s median   2.78 [min   2.63 max   3.23] | suite_ms median  1007.1 rc [0] | n=5
mold-splitdwarf  header  loop_ms median   11747.6 [min   11476.4 max   14474.5] | cpu_s median  20.86 [min  20.73 max  22.76] | suite_ms median  1035.2 rc [0] | n=5
mold-splitdwarf  test    loop_ms median    4378.3 [min    4087.4 max    6277.1] | cpu_s median   3.83 [min   3.74 max   4.21] | suite_ms median  1016.2 rc [0] | n=5
unity-lib        cc      loop_ms median    3740.0 [min    3413.6 max    4213.6] | cpu_s median   3.60 [min   3.29 max   3.94] | suite_ms median  1008.2 rc [0] | n=5
unity-lib        header  loop_ms median   11960.4 [min   11217.6 max   13776.6] | cpu_s median  19.10 [min  17.63 max  20.67] | suite_ms median   848.9 rc [0] | n=5
unity-lib        test    loop_ms median    4306.9 [min    3705.9 max    4968.5] | cpu_s median   4.04 [min   3.62 max   4.76] | suite_ms median   932.6 rc [0] | n=5
```

Reading: PCH is the largest single gain for header and test edits. mold and lld give a small gain on the `.cc` edit and on the header edit. Split DWARF is slower on the `.cc` and header edits (3.8 against 3.3 s; 13.4 against 12.6 s) and faster on the test edit (4.8 against 5.9 s), where the baseline spread is wide (3.8 to 8.4 s). unity-lib is slower than baseline on the `.cc` edit (3.7 against 3.3 s). That fits unity merging the library's three `.cc` files into one unit, but the merged unit was not inspected.

### 1.2 Sequential block runs (superseded, load-confounded)

Commands: `env -u DISPLAY -u WAYLAND_DISPLAY python3 spikes/s6-devloop/devloop_bench.py <variant> --runs 5`, run one variant after another for `baseline mold lld pch unity splitdwarf mold-splitdwarf` (`build/scratch-s6/chain.sh`), then `unity-lib` (`chain2.sh`). Each variant ran as one block, so load drifted between variants: `lld` ran at load 9 to 11 while `mold-splitdwarf` ran at 17 to 50. These medians are kept for transparency and are not used for conclusions. Raw rows: `results/sequential-<variant>.jsonl`. Columns: loop medians with min..max; cold build and configure from the cold runs.

| Variant | cc loop ms | header loop ms | test loop ms | cold build ms | configure ms |
|---|---|---|---|---|---|
| baseline | 2593.5 [2271.2..8068.9] | 9016.6 [8351.4..23813.1] | 3381.9 [2792.5..8174.6] | 25243.9 | 5657.8 |
| mold | 2317.8 [1956.9..2427.7] | 9076.2 [7431.1..9900.7] | 2876.0 [2416.7..2884.8] | 10195.7 | 2373.7 |
| lld | 1926.1 [1779.2..2148.8] | 7804.7 [7660.9..8738.4] | 2569.7 [2353.0..2761.5] | 8611.7 | 1994.7 |
| pch | 5601.7 [3372.1..6042.4] | 14698.1 [9181.9..17271.4] | 4386.3 [3765.2..6062.2] | 10173.0 | 2532.7 |
| splitdwarf | 4128.3 [3322.4..4986.9] | 12276.4 [11728.6..14667.5] | 4903.6 [4317.8..5751.0] | 16502.5 | 3547.6 |
| mold-splitdwarf | 8278.3 [4526.6..10858.3] | 40203.4 [35937.5..45102.1] | 11631.8 [8917.3..18264.6] | 14095.7 | 3176.3 |
| unity-lib | 3602.9 [2542.5..4366.2] | 11091.3 [9717.4..12692.1] | 3806.7 [3680.3..5020.9] | 15789.9 | 6147.8 |

Cold builds: 5 runs each, with an empty build directory and an empty ccache directory. `cold build ms` is the median `build_ms` of the cold runs; `configure ms` is the median configure step.

The `pch` row here shows PCH slower, which contradicts section 1.1. The interleaved run is the one used for conclusions, because every variant in it sampled the same load window.

### 1.3 Unity build failure

`unity` (`-DCMAKE_UNITY_BUILD=ON` on all targets) does not compile the test target. The cold build fails with `conflicting declaration` and `redefinition` errors, because test files define helpers with the same names in their anonymous namespaces, and unity puts those files into one translation unit. The log is `build/scratch-s6/logs/unity/cold-1.log` (not committed). It shows `MAX_INT64` declared at `base-money-allocate-test.cc:17` and again at `base-money-parse-test.cc:19`, a redefinition of `usd(int64_t)` at `base-money-allocate-test.cc:21`, and `CATALOG` defined in both `base-money-currency-test.cc:39` and `base-money-parse-test.cc:22`. `results/summaries.txt` records `build failed`. Renaming the helpers or giving each file its own namespace is needed before unity can be used on tests. The library-only variant (`unity-lib`) builds.

### 1.4 Other measurements in the same runs

- `devloop_bench.py` also times `--list-tests --reporter json` (the Catch2 discovery command): 3.3 to 12.8 ms median across variants (`run_ms` in the cold and incremental records).
- ccache: `could_not_use_precompiled_header` was counted 2 times in the PCH variant. ccache's manual says PCH needs `pch_defines` in sloppiness (`https://ccache.dev/manual/latest.html`), which the owner's configuration does not include. The PCH numbers are measured with the configured sloppiness; a different setting could change them.

## 2. Header cost with `-ftime-trace`

### Method

- Clang 23.1.5 compile commands from a configure of the same tree: `cmake -S build/scratch-s6/tree-baseline -B build/scratch-s6/bld-clang -G Ninja -DCMAKE_TOOLCHAIN_FILE=<worktree>/build/conan-s6-debug/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`.
- 70 TUs: every `src/base/**/*.cc` and every `tests/unit/base-*.cc`.
- Each TU is compiled with `-c -o <probe>/unit.o -ftime-trace=<probe>`, five passes. `-fsyntax-only` writes no trace in clang 23, so the timings include code generation at -O0.
- Per TU, header parse time is exclusive: `Source` events (async begin and end pairs in clang's trace) are paired per name and thread, and each file's child includes are subtracted.
- Command: `python3 spikes/s6-devloop/ftime_headers.py` (run under the same `DISPLAY` and wrapper conditions as section 1; see Execution). Summary: `results/ftime-summary.json`.

### Results

- Per pass, the 70 TUs spend a median of 212.4 s in header parsing (median over passes of the per-pass total).
- The median per-TU header parse time is 3.06 s (min 0.01 s, max 4.50 s, pass 1).

Category totals (median over 5 passes, summed over the 70 TUs):

| Bucket | Time |
|---|---|
| libstdc++ | 192.8 s |
| other (glibc, kernel headers) | 6.4 s |
| Catch2 | 4.0 s |
| tl::expected | 3.0 s |
| fmt | 2.9 s |
| project (`include/nacar`, `src/base`, `tests`) | 2.4 s |
| fast_float | 0.2 s |

Top headers (median over passes, total over the 70 TUs; range is min..max over passes):

| Header | Median | Range |
|---|---|---|
| `<format>` (libstdc++) | 26.3 s | 19.2..30.0 s |
| `<chrono>` (libstdc++) | 17.0 s | 12.5..18.9 s |
| `<bits/chrono_io.h>` | 13.0 s | 9.8..15.3 s |
| `<bits/stl_bvector.h>` | 9.9 s | 7.0..9.9 s |
| `<bits/basic_string.h>` | 8.4 s | 6.5..9.1 s |
| `<bits/unicode.h>` | 4.6 s | 3.2..5.0 s |
| `<bits/chrono.h>` | 4.3 s | 3.3..4.5 s |
| `<tl/expected.hpp>` | 3.0 s | 2.2..3.2 s |
| `<fmt/format.h>` | 2.1 s | 1.6..2.7 s |

Top template items (median over passes): `ParseFunctionDefinition: operator()` 3.5 s, `ParseClass: std::chrono::leap_second` 2.6 s, `ParseFunctionDefinition: __write_escape_seq` 2.5 s, `ParseClass: std::numeric_limits` 2.4 s, `InstantiateFunction: std::__format::_Seq_sink<std::basic_string<char>>::_M_reserve` 2.2 s. The full list of 25 headers and 25 templates is in `results/ftime-summary.json`.

### Why `<format>` and `<chrono>` are the cost

- `include/nacar/base/log/log.hxx` includes `clock.hxx`, which includes `instant.hxx`, which includes `<chrono>`. Checked with `clang++ -c -H` on `src/base/log/log.cc` (baseline compile command): `log.hxx` (depth 1) → `clock.hxx` (2) → `instant.hxx` (3) → `<chrono>` (4) → `<bits/chrono_io.h>` (5) → `<format>` (6).
- libstdc++ 16 `<chrono>` line 3695 includes `<bits/chrono_io.h>`; that header includes `<format>` at line 40 (checked in `/usr/include/c++/16`).
- `log.hxx` also includes `fmt/format.h` directly (depth 2), which includes `fmt/base.h` (depth 3).
- 50 of 70 TUs parse `<chrono>`. Inclusive time per TU: `<chrono>` median 1.75 s (max 2.92 s, over the TUs that include it); `<format>` median 0.83 s (max 0.97 s).

### Recommendations (not made in this spike)

1. Keep `<format>` and `<chrono>` out of public headers that most TUs reach. In libstdc++ 16, `<chrono>` pulls in `<format>`. The fix is either a rule against `<chrono>` in those headers, or an `Instant` whose public header does not expose `std::chrono`, with the conversion in a `.cc`. This is an API decision for the owner.
2. `log.hxx`: include `fmt/base.h` instead of `fmt/format.h` if the header needs only the core API (the fmt package ships it). Not measured; check with `-ftime-trace` before merging.
3. `result.hxx` includes `tl/expected.hpp`, and 42 files include `result.hxx` or `tl/expected` directly. Splitting out a header that only names `Result<T>` would help the TUs that do not need the full type. Not measured.
4. Test targets: a precompiled header is the measured win (section 1.1, test and header edits). Catch2 costs 4.0 s summed over the 70 TUs.

## 3. `.nac` loop: notification and IPC

### Method

- Watcher: `inotify` on the directory of the target file (`IN_MODIFY | IN_CLOSE_WRITE | IN_MOVED_TO`), read on a dedicated thread. The writer is the main thread and waits for each event before the next save, so events never queue. Latency = watcher stamp minus writer stamp, both `std::chrono::steady_clock` (CLOCK_MONOTONIC), the writer stamp taken before the write.
- Two save styles on a 4 KB file: in-place (`pwrite` without truncation, then close) and atomic (write a temporary file, then `rename` over the target), the style most editors use. In-place records `IN_MODIFY` (first event) and `IN_CLOSE_WRITE` separately; atomic records `IN_MOVED_TO`.
- Command: `python3 spikes/s6-devloop/latency_bench.py`, which runs `s6-notify-latency <dir> 500` and `s6-ipc-latency {socket,shm} 2000`, five times each. Build: section 3.2. Summary: `results/latency.json`.
- IPC: `fork()`ed sender and receiver on this machine. Payload 100 KB (102 400 bytes) plus a header carrying the `CLOCK_MONOTONIC` send time. Ping-pong with an acknowledgement, so each message is measured alone.
  - Socket: `socketpair(AF_UNIX, SOCK_STREAM)`. The receiver stamps after it has read the whole message.
  - Shared memory: `shm_open` and `mmap`, with two process-shared `sem_t` (ready and ack). The sender stamps before copying the payload in; the receiver copies the payload out before stamping. The stamp therefore includes both copies.

### Results (median of 5 runs; range of the 5 per-run values in brackets)

| Path | Samples per run | p50 µs | p99 µs | max µs |
|---|---|---|---|---|
| inotify, in-place save, `IN_MODIFY` | 500 | 16.8 [14.4..18.9] | 44.3 [31.3..286.0] | 227.6 |
| inotify, in-place save, `IN_CLOSE_WRITE` | 500 | 28.3 [18.5..31.3] | 51.7 [44.3..625.4] | 227.6 |
| inotify, atomic rename save, `IN_MOVED_TO` | 500 | 152.9 [116.3..172.2] | 414.0 [290.8..3374.7] | 4119.0 |
| Unix socket, 100 KB one-way | 2000 | 50.6 [43.7..57.5] | 97.0 [86.4..904.2] | 1995.9 |
| Shared memory, 100 KB one-way (includes both copies) | 2000 | 12.6 [9.2..13.3] | 23.9 [11.6..34.6] | 904.0 |

The p50, p99 and max columns are medians over the 5 runs of each run's statistic. Raw output is one line per sample, `<label> <nanoseconds>`; the per-run sample arrays are not committed, and `latency.json` keeps each run's statistics.

The in-place `IN_MODIFY` and `IN_CLOSE_WRITE` medians differ by about 11 µs at p50, so the two events are not always read together. A 20-save smoke run showed identical values for the two, so the split is not constant. The cause was not isolated.

### 3.1 Budget arithmetic for `.nac` (proposal section 22: edit to visible within 200 ms)

| Step | Measured here | Source of the rest |
|---|---|---|
| Notification (save to callback) | 17 µs (in place), 153 µs (atomic), Linux only | Windows and macOS: research, section 3.3 |
| Parse and compile of the `.nac` | not built | owned by S3 |
| State transfer | 13 µs (shared memory) or 51 µs (socket), 100 KB, Linux | only if the watcher is a separate process; in process it would be a pointer swap (design assumption, not measured) |
| One frame | not measurable headless | 16.7 ms at 60 Hz, 8.3 ms at 120 Hz; needs a display (follow-up) |

Transport takes well under 1 ms. The remaining budget (roughly 180 to 190 ms) is for parse, compile and the frame. The watcher should run in the process, with no IPC, unless a separate `nacar dev` process is chosen.

### 3.2 Build and clean-folder check

```
conan install spikes/s6-devloop --output-folder=build/conan-s6-spike --build=missing -pr:h=build/scratch-s6/profile-gcc16-debug -pr:b=build/scratch-s6/profile-gcc16-debug -s build_type=Release -s compiler.cppstd=20
cmake -S spikes/s6-devloop -B build/scratch-s6/spike-build -G Ninja -DCMAKE_TOOLCHAIN_FILE=$PWD/build/conan-s6-spike/conan_toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
ninja -C build/scratch-s6/spike-build -j 2
```

Clean-folder check: the spike directory was exported with `git archive` into `build/scratch-s6/clean-spike` and built with the same commands. `build.build.log` ends at step `[8/8] Linking CXX executable s6-notify-latency` and contains 0 lines matching `warning`. The build uses `-Wall -Wextra -Werror`. Commit `234e84d` changed no source or CMake file of the spike, so the check covers the committed sources.

### 3.3 Windows, macOS and Linux notification (research only; not run here)

- **Windows, ReadDirectoryChangesW.** Microsoft documents no latency figure. It documents that overflow returns TRUE but discards the whole buffer with `lpBytesReturned` 0, so the watcher must rescan the directory (`ERROR_NOTIFY_ENUM_DIR`); that a buffer above 64 KB fails over network shares; and three asynchronous completion modes (`GetOverlappedResult`, `GetQueuedCompletionStatus`, completion routine). Source: `https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw`. Follow-up: measure save-to-callback on Windows with the same harness.
- **macOS, FSEvents.** The `latency` argument is "the number of seconds the service should wait after hearing about an event from the kernel before passing it along" (mirrored macOS 10.8 SDK header, `https://jenkins.heirloomcomputing.com/downloads/MacOSX10.8.sdk/System/Library/Frameworks/CoreServices.framework/Frameworks/CarbonCore.framework/Headers/FSEvents.h`). The current Apple reference page was not retrievable. Chromium's FSEvents watcher uses a 0.3 s latency (`https://chromium.googlesource.com/chromium/src/base/+/master/files/file_path_watcher_fsevents.cc`). The latency is a batching delay the app chooses, and a dev loop needs it low. Follow-up: measure with latency 0 and 0.01 s on macOS.
- **Linux, inotify.** inotify(7) (`https://man7.org/linux/man-pages/man7/inotify.7.html`) describes `IN_MODIFY`, `IN_CLOSE_WRITE` and `IN_MOVED_TO` as separate events, says that a queue overflow loses events, and says that a rename is a pair of events (`IN_MOVED_FROM`, `IN_MOVED_TO`) and not atomic. The measured atomic-save row is consistent with that.

## 4. Runtime architecture (analysis and prior art)

Not prototyped. The three options were compared on documents and on the measurements above.

| Option | What it needs | Failure modes | Prior art |
|---|---|---|---|
| (a) Relaunch with state snapshot | serializable state; the cold start budget (proposal section 22: 120 ms desktop) | state schema changes break restore; focus, animations and in-flight tasks are lost unless serialized; a C++ edit still pays build and link | Measured here: `.cc` and test-file relaunch loops 2.4 to 4.8 s (section 1.1; baseline test edit 5.9 s) |
| (b) Reload user C++ as a shared library (dlopen) with the runtime alive | a stable ABI between runtime and user code (the proposal's C ABI, section 6, fits); state held outside the reloaded code or migrated; a dlopen/dlclose policy | `dlclose` only decrements a refcount, so the library is unloaded only at zero; re-opening returns the same handle; statics and globals are not reinitialised (`https://man7.org/linux/man-pages/man3/dlopen.3.html`); stale function pointers and objects on the stack; layout changes need migration (Live++); constructor defaults do not update existing instances (Unreal) | Live++ patches machine code of the running process. Its docs say a layout change needs migration hooks, objects on the stack cannot be migrated, and a synchronized agent avoids patching mid-frame (`https://liveplusplus.tech/docs/documentation.html`). Unreal Live Coding rebuilds and patches the running binary; its docs say it is not available on consoles or mobile devices and crashes when the editor shuts down (`https://dev.epicgames.com/documentation/en-us/unreal-engine/using-live-coding-to-recompile-unreal-engine-applications-at-runtime`) |
| (c) Only `.nac` reloads live; C++ relaunches | `.nac` as data (the proposal's bytecode path, section 9.2, is the same in dev and release); a state contract for the components; an in-process file watcher | a `.nac` that calls a C++ signature that changed needs the contract regenerated, which is a C++ edit; state that does not survive a contract change; cached component types | Flutter hot reload keeps state; `main()` and `initState()` are not rerun; globals and static fields are not reinitialised (`https://docs.flutter.dev/tools/hot-reload`). Qt: clearing the QML component cache makes new instances use the new type while existing objects keep the old one (`https://doc.qt.io/QT-6/qqmlengine.html`) |

Platform constraints that rule out (b) as a shipped mechanism, not only as a dev tool:

- Apple guideline 2.5.2: apps "may not download, install, or execute code which introduces or changes features or functionality of the app" (`https://developer.apple.com/app-store/review/guidelines/`). The text has no exception for interpreted code. Whether code bundled in the app is covered was not researched.
- Android 10 behaviour changes, for apps targeting Android 10 (API 29) and later: untrusted apps cannot execute files in the app's home directory with `execve()`, and libraries opened writable and modified in memory are not allowed (`https://developer.android.com/about/versions/10/behavior-changes-10`). Whether `dlopen()` of a freshly written `.so` under app data is allowed on a given device was not settled: sources disagree. Verify on a device before relying on it.
- Windows: a loaded DLL cannot be overwritten. Reports from .NET plugin hosts say the file stays locked after unload (dotnet/docs issue #14642, `https://github.com/dotnet/docs/issues/14642`, and DotNetCorePlugins issue #93). These are anecdotal and not about C++. A shadow copy is the usual workaround. Not verified for nacar.

Conclusion: (c) matches the proposal's single bytecode runtime and needs no native code reload. (a) covers C++ edits within budget on this machine for `.cc` and test-file edits. (b) would need an ABI and state design, and has platform restrictions on phones, so it is deferred.

## What was not measured, and why

- **Windows and macOS** (file notification latency, build and link times, PCH, mold availability): the machine runs Linux only. Section 3.3 gives the research and follow-ups.
- **iOS and Android loops**: not available here. The proposal's device budgets (1 s for `.nac`, 15 s for C++) are untested.
- **A shared runtime library** (the proposal's `libnacar` shared in dev, so that only the user `.cc` is recompiled and linked): the test binaries link static libraries, so the link cost of a shared runtime was not measured.
- **Relaunch of a real app**: there is no app. The relaunch proxy is process start plus one test. App start (cold start budget 120 ms) is not measured.
- **Full base-layer header edit**: the brief asked for one-line edits in one target, so the header result covers one test binary (6 TUs). A full-base-layer measurement is a follow-up.
- **A quiet machine**: every run shared the machine (load 9 to 50). The interleaved run is the best available comparison; a quiet-machine run is a follow-up.
- **Wrapper compliance**: the measurement runs were not wrapped in `~/.local/bin/nacar-capped` (see Machine and versions, Execution).
- **Release builds** (-O2, LTO, split DWARF with `--gdb-index`): not measured.
- **Cache hits**: every incremental edit is unique, so each run is a worst case for ccache. Reverting an edit would hit the cache; that scenario was not measured.
- **`.nac` parse and compile, and one frame**: owned by S3 and the presentation spikes; not built here.
- **dlopen prototype (option b)**: not built. The analysis relies on the documents above.
- **Unity on test targets**: does not compile. Fixing the test files is out of scope for a spike.

## Recommendation

See `docs/decisions/0012-development-loop.md` (Proposed). In short:

1. C++ loop: relaunch with a state snapshot, not in-process C++ reload, for the first release. Stay inside budget with (i) mold or lld on Linux, (ii) precompiled headers for test targets, (iii) no unity for tests, (iv) header hygiene from section 2, so that header edits stop costing 7 to 13 s.
2. `.nac` loop: in-process reload of the bytecode with state preserved. Notification and state transfer are far under budget; the budget goes to parse, compile and the frame.
3. Before accepting the design: rerun the header edit on a quiet machine after the hygiene changes, measure the full base layer, and measure Windows and macOS file notification.

## Reproduce

Harness and results: `spikes/s6-devloop/` (`devloop_bench.py`, `interleave_bench.py`, `latency_bench.py`, `ftime_headers.py`, `notify-latency.cc`, `ipc-latency.cc`, `CMakeLists.txt`, `conanfile.txt`, `results/`). Scratch output goes to `build/scratch-s6/`, which is gitignored.

1. Profile: create `build/scratch-s6/profile-gcc16-debug` with the content above.
2. Repository dependencies: `conan install . --output-folder=build/conan-s6-debug --build=missing -pr:h=build/scratch-s6/profile-gcc16-debug -pr:b=build/scratch-s6/profile-gcc16-debug -s compiler.cppstd=20`.
3. Variants: `env -u DISPLAY -u WAYLAND_DISPLAY ~/.local/bin/nacar-capped python3 spikes/s6-devloop/devloop_bench.py <variant> --runs 5` for each variant. This creates `build/scratch-s6/tree-<variant>` from `git archive HEAD`. The measurement runs did not use the wrapper (see Execution).
4. Interleaved table: `python3 spikes/s6-devloop/interleave_bench.py`, after step 3.
5. Latency: build section 3.2, then `python3 spikes/s6-devloop/latency_bench.py`.
6. Header profile: configure the clang tree (command in section 2), then `python3 spikes/s6-devloop/ftime_headers.py`.

## Sources

- Proposal (Spanish): `research_notes/Framework UI propio/propuesta-nacar-v2-cpp.md`, sections 6, 9.2, 20, 21, 22, 26 and Appendix C.
- Flutter hot reload: `https://docs.flutter.dev/tools/hot-reload`
- Live++ documentation: `https://liveplusplus.tech/docs/documentation.html`
- Unreal Engine Live Coding: `https://dev.epicgames.com/documentation/en-us/unreal-engine/using-live-coding-to-recompile-unreal-engine-applications-at-runtime`
- Qt QQmlEngine: `https://doc.qt.io/QT-6/qqmlengine.html`
- dlopen(3): `https://man7.org/linux/man-pages/man3/dlopen.3.html`
- inotify(7): `https://man7.org/linux/man-pages/man7/inotify.7.html`
- ReadDirectoryChangesW: `https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw`
- FSEvents latency (mirrored SDK header): `https://jenkins.heirloomcomputing.com/downloads/MacOSX10.8.sdk/System/Library/Frameworks/CoreServices.framework/Frameworks/CarbonCore.framework/Headers/FSEvents.h`
- Chromium FSEvents watcher (0.3 s latency): `https://chromium.googlesource.com/chromium/src/base/+/master/files/file_path_watcher_fsevents.cc`
- Android 10 behaviour changes: `https://developer.android.com/about/versions/10/behavior-changes-10`
- Apple App Review Guideline 2.5.2: `https://developer.apple.com/app-store/review/guidelines/`
- .NET hot-reload file locking (anecdotal): `https://github.com/dotnet/docs/issues/14642`
- ccache manual (PCH, direct mode, sloppiness): `https://ccache.dev/manual/latest.html`
- Clang user manual (`-ftime-trace` output format and default granularity of 500 µs): `https://clang.llvm.org/docs/UsersManual.html`
- libstdc++ 16 headers: `/usr/include/c++/16/chrono` (line 3695) and `/usr/include/c++/16/bits/chrono_io.h` (line 40), checked locally.
