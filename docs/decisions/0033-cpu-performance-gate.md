# 0033. CPU performance gate: instruction counts and relative wall clock

Status: Proposed, 2026-12-16 (implementer). Only the owner accepts this record.

## Context

The perf gate of `nacar-gate perf` compares medians of wall-clock metrics with
absolute budgets. Section 22 of the proposal sets desktop targets (for example
`frame-p95` 1 ms, `scroll-p99` 8.3 ms, hello world 120 ms cold start). A CI
runner is a shared VM, so a timing budget set on it encodes the load of the
machine, not the code. Measured on this host (16 cores, load average 33 to 38
during the runs):

- `nacar-bench-scene` wall-clock metrics over 10 runs of the same binary have a
  coefficient of variation of 12.5 % (`colour-update-ns`), 21.4 %
  (`hit-tests-10k-ns`), 25.8 % (`layout-pass-ns`) and 38.2 %
  (`move-subtree-update-ns`). Scratch files: `build/scratch-wall-noise/all.txt`.
- The instruction count of the same benchmark under Cachegrind, over 10 runs,
  spans 199 instructions out of 20 793 639 454 (range / mean = 9.6e-9).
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

1. Two gates for the benchmark `nacar-bench-scene`, both comparing head with
   base in one job on the same runner, so that glibc's CPU-dependent ifunc
   selection cannot differ between the two:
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
     the four metrics (four tests, family-wise about 0.01). It runs nightly.
2. `nacar-bench-scene` takes one measurement per process. The in-process loop
   of five repeats and its median were removed, because the gate does the
   repetition, and each Valgrind run of five repeats took about 10 minutes.
   The absolute perf gate still takes the median over five processes, so its
   behaviour is unchanged.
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
   Valgrind is a CI-only host tool, run as a separate process, never linked or
   shipped, with the same standing as GCC (GPL-3.0-or-later) and binutils, which
   already build the project. The owner may revisit this. If the owner wants a
   record, GPL-3.0-or-later must be added to the allowlist first.
6. Platforms, from the Valgrind 3.28.1 NEWS file:
   - Linux x86_64 (the CI runner `ubuntu-24.04`) is supported and is the only
     platform wired here.
   - Linux arm64 is supported by Valgrind (`coregrind/m_dispatch/dispatch-arm64-linux.S`
     is in the tree), but no arm64 runner is wired in this change. Open.
   - macOS is supported only for amd64 and only up to Ventura 13. Hosted macOS
     arm64 runners cannot run it. No macOS deterministic gate.
   - Windows is not listed. No Windows deterministic gate.
7. Margins.
   - Instructions: 0.1 %. Measured spread of the same binary is 1e-8 across ten
     runs, and 53 and 176 instructions (below 1e-5) between the two sides of two
     clean gate runs built from identical bytes. A 1 % margin, which was the first value, would
     hide every regression under 1 %, and ADR 0031 does not allow a looser budget
     to hide a symptom.
   - Wall clock: 5 % with alpha 0.0025. The margin is the design value. The
     p-value does the work of noise rejection, and the measured power limit is
     stated under Consequences.
8. Pull requests run the instructions gate. The nightly run at 04:17 UTC runs
   the wall-clock gate on the newest commit against the newest commit at least
   25 hours older, so one day of changes is measured together. A base that does
   not register `nacar-bench-scene` is not built: the job prints a notice, and the
   gate reports the target as pending with exit 0.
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
  `Scene::update`, `src/scene/scene-update.cc`) raised the count from
  20 793 610 538 to 22 490 961 344 instructions, +8.16 %, against a 0.1 % limit of
  20 814 404 148, and the gate exited 1 with `instructions: failed`. The clean tree
  passed with exit 0 (head 20 793 610 545).
- The instructions gate cannot see time. A change that costs the same instructions
  but more cache misses or branch mispredictions passes. The wall-clock gate is
  the only check of that, and it is weak (below).
- Wall clock is weak on this host. With n = 30 per side, alpha 0.0025 and 80 %
  power, the smallest effect the test resolves is about one per-run coefficient
  of variation: about 12 % for `colour-update-ns`, 21 % for `hit-tests-10k-ns`,
  26 % for `layout-pass-ns` and 38 % for `move-subtree-update-ns`. A 5 % margin
  is therefore a design value that this host cannot reach. In the planted run the
  wall-clock gate found the planted +20.4 % on `layout-pass-ns` (p = 2e-6) and did
  not find the planted change on `move-subtree-update-ns` (noise of 38 %). The
  wall-clock gate is a nightly backstop for large regressions, not a precise check.
- Absolute counts differ by a few instructions between invocations even for an
  identical binary (53 and 176 in two clean runs). The gate compares
  head and base in the same job, and each child gets exactly the environment of
  `measurementEnvironment` (`PATH` and `LC_ALL=C`, plus `NACAR_BENCH_METRICS_FILE`
  in wall-clock runs; `tools/gates/process-linux.cc` passes that list as `envp`),
  so this does not affect the decision.
- Valgrind is a new host dependency of the CI job. On a cache miss the job builds
  Valgrind from source; that build time was not measured on the runner. The job
  also downloads the tarball from sourceware.org, a host that `ci.yml` does not
  use today.
- A base that does not register `nacar-bench-scene` (for example `main` before
  the bench is merged) is not built, so the job does not fail at the build step.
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

## Sources

Listed in Context. Repository facts: `tests/bench/scene-bench.cc`,
`tools/gates/regression-gate.cc`, `tools/gates/budget-math.cc` (function
`mannWhitneyPValue`), `budgets/budgets.toml` (`scene-instructions`,
`scene-*-wall`), `.github/workflows/perf.yml`, `docs/reference/gates/regression.md`.
