# 0033. CPU performance gate: instruction counts and relative wall clock

Status: Proposed, 2026-12-16 (implementer). Only the owner accepts this record.

## Context

The perf gate of `nacar-gate perf` compares medians of wall-clock metrics with
absolute budgets. Section 22 of the proposal sets desktop targets (for example
`frame-p95` 1 ms, `scroll-p99` 8.3 ms, hello world 120 ms cold start). A CI
runner is a shared VM, so a timing budget set on it encodes the load of the
machine, not the code. Measured on this host (16 cores, load average 33 to 38
during the runs):

- Wall-clock metrics over 10 processes of the same binary on the split tree have a
  coefficient of variation of 2.9 % (`colour-update-ns`), 27.4 % (`hit-tests-10k-ns`),
  23.9 % (`layout-pass-ns`), 28.2 % (`move-subtree-update-ns`) and 24.6 %
  (`nested-layout-pass-ns`) in `nacar-bench-scene`, and 0.75 % for
  `hit-overlap-skipped-p50-ns` in `nacar-bench-hit`. Scratch files:
  `build/scratch-merge/noise/`.
- Before the split, ten Cachegrind runs of the single-measurement bench spanned 199
  instructions out of 20 793 639 454 (range / mean = 9.6e-9). That bench no longer
  exists; Decision 7 gives the figures for the split tree.
- The bench took its median inside one process (five timings). Under the load
  above its wall time was about 3 times its user CPU time in the first native
  run (50.8 s wall, 17.1 s user), so wall clock mostly measures the host.

The question is which metric a CI gate can trust without a dedicated runner.
Options were checked against the research below. No option that needs a
service account or a Bencher server was taken, because the repository has
neither.

Research, all read on 2026-12-16:

- SQLite, CPU measurements: cachegrind cycle counts over about 30 000 SQL
  statements repeat well enough to see changes of 0.05 to 0.1 %; the method
  does not measure I/O. https://sqlite.org/cpu.html
- rustc-perf uses `instructions:u` on dedicated collector hardware, because
  instruction counts are stable where timings are not; its triage log labels a
  0.1 % change as noise. https://internals.rust-lang.org/t/what-is-perf-rust-lang-org-measuring-and-why-is-instructions-u-the-default/9815
- Gungraun (formerly iai-callgrind) gates on `--callgrind-limits ir=N%` and
  exits with code 3 when a limit is exceeded. Its docs report about 0.5 %
  variance between builds and about 0.1 % between runs, and it is Linux-only
  because it needs Valgrind. https://github.com/gungraun/gungraun/blob/main/docs/src/cli_and_env/basics.md
- CodSpeed runs benchmarks under a modified Callgrind. It needs a token or OIDC
  and a repository registered with the service, and it is not usable without
  that account. Its claim of under 1 % variance was not verified here.
  https://codspeed.io/docs/integrations/ci/github-actions/configuration
- Bencher thresholds (`static`, `percentage`, `z_score`, `t_test`, `iqr`) need a
  Bencher server and a history of results. The README gives Apache-2.0 or MIT,
  and the hosted plans are separate. https://bencher.dev/docs/explanation/thresholds/
- Google Benchmark `compare.py` runs the baseline and the contender one after
  the other, not interleaved. Its Mann-Whitney test uses `scipy`, which is not
  in this toolchain. `tools/compare.py` and `tools/gbench/report.py` in the
  Google Benchmark tree.
- Chromium Pinpoint runs A/B on Chromium's lab machines. It is not usable here.
- QEMU TCG instruction counting (`tests/tcg/plugins/insn.c`, GPL-2.0-or-later)
  is 20 to 300 times slower than native, according to a QEMU blog post. It would
  need a QEMU build in CI.
- Laaber, Scheuner and Leitner, "Software Microbenchmarking in the Cloud. How
  Bad is it Really?", EMSE 2019: cloud timings have a coefficient of variation
  from 0.03 % to over 100 %, and changes below 5 % are not reliably detected.
  The paper's URL was not opened in this work; the figures are as cited in the
  duet-benchmarking literature.
- Hosted GitHub runners are Azure VMs without a PMU. `perf_event_open` fails
  with ENOENT even when `perf_event_paranoid` is lowered (reports on
  actions/runner-images#4974). So `perf stat` cannot be used in CI.
- DynamoRIO was looked at but not chosen. Its licence and the instruction-count
  semantics of `drcachesim` were not verified in this work.

## Decision

1. Two gates for the benchmarks `nacar-bench-scene` and `nacar-bench-hit`, both
   comparing head with base in one job on the same runner, so that glibc's
   CPU-dependent ifunc selection cannot differ between the two:
   - `nacar-gate instructions <head> <base>` runs each binary once under
     `valgrind --tool=cachegrind --cache-sim=no` and reads the `summary:` line.
     Budget kind `instructions`, unit `count`, margin 0.1 %. It is the blocking
     gate for pull requests.
   - `nacar-gate wall-clock <head> <base>` runs each binary 30 times in
     interleaved order (base first on even runs), and gives each run its own
     process. It reads the metric lines written to `NACAR_BENCH_METRICS_FILE`
     and runs a two-sided Mann-Whitney U test with normal approximation, tie
     correction and continuity correction (`mannWhitneyPValue` in
     `tools/gates/budget-math.cc`). A metric is regressed when p is below its
     alpha and the head median is above the base median times (100 + margin) / 100.
     Budget kind `wall-clock`, unit `ns`, margin 5 %, alpha 0.0025 for each of
     the five metrics: the four scene metrics and `hit-overlap-skipped-p50-ns`
     of `nacar-bench-hit` (five tests, family-wise at most 0.0125). It runs nightly.
     The instructions budgets are `scene-instructions` and `hit-instructions`.
2. Each process of `nacar-bench-scene` and `nacar-bench-hit` prints one value per
   metric, and that value is the sample for the relative gates. `nacar-bench-scene`
   takes the median of five in-process repeats of each measure. `colour-update-ns`
   is the mean of 500 updates per repeat, because one update takes about a
   microsecond and a single timing of it is dominated by the clock.
   `nacar-bench-hit` takes p50 and p95 of 10,000 individually timed hit tests on
   each of four trees, building and freeing one tree at a time, and the median
   `clock-read-ns`. The wall-clock gate treats each process as one sample; the
   instructions gate counts the whole process. The benches were split because the
   combined bench measured a peak RSS of 40 MB against the 14 MB scene budget. The
   absolute perf gate still takes the median over five processes, so its behaviour
   is unchanged.
3. Section 22 timing budgets are not checked by CI VMs. They are proven on real
   desktop hardware with `nacar-gate perf` on a quiet machine, with the load
   average recorded and the result stored under `docs/reports/perf/`. That
   folder and that procedure are not yet created. Windows and macOS desktops are
   not measured by any gate yet.
4. Valgrind reaches the CI runner through the `perf.yml` job only. It is pinned:
   - version 3.28.1, from https://sourceware.org/pub/valgrind/valgrind-3.28.1.tar.bz2;
   - sha256 `7e3b7a78a2a98bb66152568307c6ada34fa792f5a284d4b684b8dabae508edcb`,
     checked with `sha256sum --check` before extraction. The sha512 of the same
     tarball was also checked against https://sourceware.org/pub/valgrind/sha512.sum
     (`valgrind-3.28.1.tar.bz2: OK`). The PGP signature was not checked;
   - built from source in `$RUNNER_TEMP/valgrind-3.28.1` with `./configure` and
     `make install`, cached under a key of version, sha256 and runner OS and
     architecture, and put on `GITHUB_PATH`. `valgrind --version` must print
     `valgrind-3.28.1`.
   - Valgrind is a CI tool only. No source, Conan recipe or shipped artefact
     references it (checked with `grep -rIl valgrind`). It is never linked or
     shipped.
5. Licence. Valgrind 3.28.1 is GPL-3.0-or-later, not GPL-2.0 as the coordinator
   message said: `README` line 54 reads "licensed under the GNU General Public
   License, version 3", and the core sources carry "either version 3 of the
   License, or (at your option) any later version". Its licence is not on
   `licenses/allowlist.txt` or `licenses/allowlist-test.txt`. The licences gate
   rejects a record with a term outside those lists
   (`tools/gates/licenses-gate.cc` line 486), and `docs/reference/gates/licenses.md`
   line 298 says such a term waits for an owner decision and is not added by the
   branch. This record therefore adds no entry to `licenses/third-party.txt`. It
   relies on the owner decision of 2026-12-15 in `docs/reference/gates/licenses.md`
   ("What the gate does not cover"), which places host build and test tools
   outside the gate. Valgrind is not named there. Auditor decision of 2026-12-16:
   a CI-only host tool run as a separate process, never linked or shipped, the
   same standing as GCC (GPL-3.0-or-later) and binutils already used to build; the
   owner may revisit this.
6. Platforms, from the Valgrind 3.28.1 NEWS file:
   - Linux x86_64 (the CI runner `ubuntu-24.04`) is supported and is the only
     platform wired here.
   - Linux arm64 is supported by Valgrind (`coregrind/m_dispatch/dispatch-arm64-linux.S`
     is in the tree), but no arm64 runner is wired in this change. Open.
   - macOS is supported only for amd64 and only up to Ventura 13. Hosted macOS
     arm64 runners cannot run it. No macOS deterministic gate.
   - Windows is not listed. No Windows deterministic gate.
7. Margins.
   - Instructions: 0.1 %. In the clean run of the split tree, two identical
     `nacar-bench-scene` binaries differed by 225 instructions (1.0e-8 of
     22.3 G) and two identical `nacar-bench-hit` binaries by 11 390 (1.1e-6 of
     10.6 G). The hit bench sorts its timed samples, so its path follows the timings.
     A 1 % margin, which was the first value, would hide every regression under 1 %,
     and ADR 0031 does not allow a looser budget to hide a symptom.
   - Wall clock: 5 % with alpha 0.0025. The margin is the design value. The
     p-value does the work of noise rejection, and the measured power limit is
     stated under Consequences.
8. Pull requests run the instructions gate. The nightly run at 04:17 UTC runs
   the wall-clock gate on the newest commit against the newest commit at least
   25 hours older, so one day of changes is measured together. A base that does
   not register `nacar-bench-scene` or `nacar-bench-hit` is not built: the job prints
   a notice for each, and the gate reports the target as pending with exit 0.
9. An intended increase. The instructions gate exits 1 when a count is over its
   limit. The pull request job accepts that exit when the pull request carries the
   label `perf-regression-accepted`: it prints the comparison, then
   `::notice::regression accepted by label perf-regression-accepted`, and exits 0.
   Every other exit code, including 2 and above, still fails the job. The label
   reaches the script through an environment variable built with `toJSON`, not by
   interpolation into the script. The gate binary is unchanged. Only repository
   writers can set labels, and the pull request timeline records who added or
   removed the label. The coordinator cites rust-lang's `perf-regression-triaged`
   as the precedent; that was not checked in this work.

## Consequences

- The instructions gate catches a real code change of the kind planted here.
  The planted regression (a redundant second refresh traversal in
  `Scene::update`, `src/scene/scene-update.cc`), run on the split tree, raised
  `nacar-bench-scene` from 22 278 729 677 to 32 513 184 022 instructions, +45.97 %,
  against a 0.1 % limit of 22 301 008 407, and `nacar-bench-hit` from
  10 588 299 211 to 10 627 255 711, +0.37 %, against a limit of 10 598 887 510.
  Both budgets failed and the gate exited 1 with `instructions: failed`. The clean
  tree passed with exit 0 (scene 22 278 729 811 against 22 278 729 586; hit
  10 588 182 323 against 10 588 193 713). The earlier plant on the pre-split bench
  gave +8.16 % (20 793 610 538 to 22 490 961 344); that bench measures different
  work, so the two figures are not comparable.
- Cost. The instructions gate, both budgets with head and base, took 17.4 minutes
  in the planted run and 13.1 minutes in the clean run on this host, under a load
  of about 40 to 45. That is four Cachegrind runs. The job has a 60-minute timeout
  that also covers the Conan install, the Valgrind build on a cache miss and the
  builds. None of those was measured on the runner. The wall-clock job runs 60
  processes per target. Under load the scene bench takes about 21 s per process and
  the hit bench about 3.5 s, so the nightly job adds about 25 minutes.
- The instructions gate cannot see time. A change that costs the same instructions
  but more cache misses or branch mispredictions passes. The wall-clock gate is
  the only check of that, and it is weak (below).
- Wall clock is weak on this host. With n = 30 per side, alpha 0.0025 and 80 %
  power, the smallest effect the test resolves is about one per-process coefficient
  of variation. Measured over 10 processes on the split tree, on a host under a load
  of about 50: 2.9 % for `colour-update-ns`, 27.4 % for `hit-tests-10k-ns`, 23.9 %
  for `layout-pass-ns`, 28.2 % for `move-subtree-update-ns` and 24.6 % for
  `nested-layout-pass-ns`, all in `nacar-bench-scene`, and 0.75 % for
  `hit-overlap-skipped-p50-ns` in `nacar-bench-hit`. A 5 % margin is therefore
  reachable only for colour and for the hit overlap metric. The planted wall-clock
  run (+20.4 % on `layout-pass-ns`, p = 2e-6, and no detection on
  `move-subtree-update-ns`) was made on the pre-split bench and was not repeated on
  the split bench. The wall-clock gate is a nightly backstop for large regressions,
  not a precise check.
- Absolute counts differ by a few instructions between invocations even for an
  identical binary (225 for the scene and 11 390 for the hit bench, in the clean
  run). The gate compares
  head and base in the same job, and each child gets exactly the environment of
  `measurementEnvironment` (`PATH` and `LC_ALL=C`, plus `NACAR_BENCH_METRICS_FILE`
  in wall-clock runs; `tools/gates/process-linux.cc` passes that list as `envp`),
  so this does not affect the decision.
- Valgrind is a new host dependency of the CI job. On a cache miss the job builds
  Valgrind from source; that build time was not measured on the runner. The job
  also downloads the tarball from sourceware.org, a host that `ci.yml` does not
  use today.
- A base that does not register `nacar-bench-scene` or `nacar-bench-hit` (for example
  `main` before the benches are merged) is not built, so the job does not fail at the build step.
  The gate reports the target as pending, and the fixtures
  `gate-instructions-pass-not-registered-in-base` and
  `gate-wall-clock-pass-not-registered-in-base` check that result.
- The label of Decision 9 is an override that a writer sets. It lets an intended
  increase through without changing the budget, and the timeline shows who did
  it. A writer who sets it on a real regression also passes it; the review of the
  label is the control.

## Open

- Section 22 desktop procedure and `docs/reports/perf/`: not created.
- Windows and macOS timings: not measured by any gate.
- arm64 Linux instructions gate: not wired.
- Whether the nightly wall-clock gate should block the schedule or only report.
  It is written to fail the scheduled run, which is the default of the workflow.
- A wall-clock gate with usable power (for example a dedicated runner, or many
  more interleaved runs) is not designed here.

## Alternatives

- `perf stat` with hardware counters: not available on hosted runners (see Context).
- CodSpeed: needs a service account and token; not chosen.
- Bencher: needs a server and history; not chosen.
- Gungraun: a benchmarking framework for Rust binaries that runs Callgrind. This
  repository's benchmarks are C++ executables, so it would need a harness and a
  Rust toolchain for a gate that the Valgrind command already covers; not chosen.
- Google Benchmark `compare.py`: does not interleave, and needs scipy; not chosen.
- Chromium Pinpoint, QEMU TCG, DynamoRIO: see Context.
- A single absolute wall-clock budget on a shared runner: rejected, because the
  measured spread is larger than any sensible margin.

## Amendment 2026-12-17: text frame instructions gate

`nacar-bench-text-frame` joins the instructions gate. Its budget
`text-frame-instructions` is relative to the base, with margin 0.1 % and the
Linux platform, as `scene-instructions` is. The instructions budgets are now
`scene-instructions`, `hit-instructions` and `text-frame-instructions`.

Why: the first layout and rasterization of a text node run on the cold-start
path, before a first frame can draw its text. The text store change that cut
that work by about 34x (commit 8f46ce7) had no guard, so a later change could
undo it without any gate failing.

The bench registers with the argument `instructions`. That run keeps both
paths, the first layout (5 rounds of 200 nodes) and one text change (200
changes), so it stays cheap under cachegrind. Run without arguments, the bench
does 50 rounds and 1,000 changes, for local measurement only; it is not gated.

## Amendment 2026-12-17: benchmark targets from the budgets

The jobs of `perf.yml` name no benchmark. They build the head targets that
`nacar-gate benchmark-targets <kind> <root>` prints for their kind, and they build
the base target of each of those that the base manifest registers. The list
`nacar-bench-scene` and `nacar-bench-hit` in Decision 8 and in Consequences is the
list at the time of the decision. This amendment supersedes it. The notice and
the pending result for an unregistered base are unchanged.

Why: the two jobs kept their own hardcoded lists, and the lists had drifted. A new
budget whose benchmark was missing from the list failed the job with BUILD_MISSING
until someone edited the workflow by hand. The first real run of the workflow,
on PR #2, also failed with `ccache: not found`, because the jobs did not install
ccache, which the release preset uses as the compiler launcher.

## Amendment, 2026-12-17: VK_DRIVER_FILES reaches the measured children

The render-gpu benchmark draws through Vulkan. The Vulkan loader on a Linux
runner enumerates every installed ICD, including the Intel, Radeon and nouveau
drivers that `mesa-vulkan-drivers` also installs, so without a pin the device
would be whichever driver answers first. The benchmark has to run on lavapipe
(`lvp_icd*.json`), and the rule for GPU binaries is that `VK_DRIVER_FILES` names
that file.

- `measurementEnvironment` now forwards `VK_DRIVER_FILES` when the calling
  process sets it. Nothing else is added, so the children still get `PATH`,
  `LC_ALL=C` and the metrics file, and nothing from the caller's environment
  leaks in. A bench that needs a driver pin must read it from its environment
  rather than set it itself: `setenv` is on the banned list in
  `tools/gates/banned-gate.cc`, and the gate applies it to `tests/` too.
- `nacar-bench-render-gpu` refuses to run when `VK_DRIVER_FILES` is unset, so a
  measurement is never taken from an unpinned loader.
- The wall-clock job of the perf workflow sets `VK_DRIVER_FILES` to the first
  `lvp_icd*.json` on the runner before its gate runs, because it runs the device
  benchmark. The instructions job runs only device-free benchmarks and does not
  set it.
- Lavapipe threads are not pinned (`LP_NUM_THREADS` is not set). Measured on the
  same bench (build and upload only): unset 1 314 052 853, `LP_NUM_THREADS=0`
  1 313 814 502, `LP_NUM_THREADS=4` 1 313 998 090 instructions, a spread of
  0.018 %. That was measured while `render-gpu-instructions` still counted the
  device bench. The budget now counts `nacar-bench-render-gpu-build`, which
  creates no device (ADR 0040), so lavapipe reaches no instructions budget. The
  instructions budgets are `scene-instructions`, `hit-instructions`,
  `text-frame-instructions` and `render-gpu-instructions`.

## Sources

Listed in Context. Repository facts: `tests/bench/scene-bench.cc`,
`tools/gates/regression-gate.cc`, `tools/gates/budget-math.cc` (function
`mannWhitneyPValue`), `budgets/budgets.toml` (`scene-instructions`,
`scene-*-wall`), `.github/workflows/perf.yml`, `docs/reference/gates/regression.md`.
