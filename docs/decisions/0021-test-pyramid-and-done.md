# 0021. Test pyramid and the definition of done

Status: Accepted, 2026-12-15 (owner).

## Context

The proposal sets the test levels in §19.1, a table with one gate per level. The
CI matrix is §19.2, and the definition of done is §19.3, a list of seven items.
§4.1 gives the test rules T1 to T6: every unit has its test (T1, with coverage
targets of 90 % lines and 80 % branches "se fija en F0"), deterministic tests
with an injected clock and no sleep (T2), a failing fixture for every gate (T3),
sanitizers in CI and a fuzzer for each parser (T4), a golden image and an
accessibility snapshot for each exported component (T5), and the §22 budgets as
tests (T6). §4.4 lists the `test`, `sanitize` and `fuzz` gates. This record covers
Appendix C 0024. The owner's list in §28 has no item on the test pyramid. Item 12
fixes the layout of the unit tests, `tests/unit/{módulo}-{tema}-test.cc`.

The repository has these test layers:

- **Unit tests.** 54 `.cc` files in `tests/unit/`, built by 20 `nacar_unit_test`
  calls in `tests/unit/CMakeLists.txt`. Each target runs with Catch2 through
  `catch_discover_tests`. Names follow `{module}-{subject}-test.cc` (the layout
  gate checks this).
- **Test doubles.** `include/nacar/test/` has `ManualClock`, `FixedZone`,
  `CaptureSink`, `SeededRandom` and a run helper. RULES.md says only test targets
  link them.
- **Seeded property-style tests.** The money tests run random cases with fixed
  seeds (`SeededRandom{20261214U}` and `{20261215U}`, in
  `tests/unit/base-money-arithmetic-test.cc`), and compare with an `int64` oracle.
- **Probes.** `nacar_probe_test` builds four probe programs (`base-async`,
  `base-id`, `base-log`, `base-time-tz`) in `tests/probes/`. `cmake/nacar-check-probe.cmake`
  checks the outcome. The hardening check (`tests/hardening/`) runs one probe
  that indexes a vector out of range.
- **Compile tests.** `tests/compile/CMakeLists.txt` has two ctest entries, run by
  `cmake/nacar-compile-check.cmake`. The file of disabled calls must compile
  (`log-min-level-disabled-calls-compile`). The file of an enabled call must not
  compile (`log-min-level-enabled-call-rejected`).
- **ABI tests.** `abi-c` (a C program) and `abi-symbols` (the export list against
  `abi/nacar.symbols`) in `tests/abi/CMakeLists.txt`, and the Rust hello world
  (`rust-build`, `rust-test`, `rust-hello`) in `tests/rust/CMakeLists.txt`.
  in `tests/abi/CMakeLists.txt`.
- **Fuzz targets.** 14 targets in `tests/fuzz/CMakeLists.txt`: UTF-8, grapheme,
  JSON parsing, money parsing, civil date and time, instant, `toInstant`, TZif,
  packed tzdata, POSIX TZ, zone names, zone environment and tzdata lookup. The
  corpora are in `tests/fuzz/corpus/`, and `docs/reference/fuzzing.md` describes
  them.
- **Gate fixtures.** `tests/gates/` has passing and failing fixtures for the
  `comments`, `banned`, `layout` and `log-content` checks, and their ctest
  entries (ADR 0016).
- **Sanitizers.** The `asan` and `tsan` presets build the whole suite with Clang.

What CI runs (`.github/workflows/ci.yml` and `platforms.yml`):

- `distributions`: the debug preset (GCC) in six containers, with
  `ctest --preset debug -E ^format$`.
- `sanitizers`: the `asan` and `tsan` presets on archlinux, with the same ctest
  command.
- `fuzz`: `ctest --preset fuzz -L fuzz`, 60 s per target on pull requests and
  3600 s per target on the nightly schedule.
- `gates`: the four gate checks, the format check and the `tidy` target.
- `platforms.yml`: Windows (MSVC, clang-cl, arm64), macOS (Xcode 26), the iOS
  simulator, the Android emulator and Wine. On Windows, macOS and the iOS
  simulator, a failing test fails the job. The Android and Wine steps run ctest
  with `|| true`, and then compare the failing tests with the lists in
  `.github/expected-failures/`. The MinGW expected-failure lists are empty
  (`docs/reference/platforms/windows.md`).

The definition of done is in `RULES.md` (section Definition of done). It has seven
bullets: no warnings with `-Werror` on GCC and Clang, no clang-tidy diagnostics,
clean clang-format, passing `asan` and `tsan` runs, a test for every public
function and error path, no comments, no `NOLINT`, no banned construct and no
`[[nodiscard]]` on a function, and documentation in the same change.

## Decision

- The test levels are the ones in the table below. A level that is not in the
  repository is open work and is not claimed as done.
- The definition of done is the list in `RULES.md`. It is the working list for
  each change. The items of §19.3 that `RULES.md` does not list (coverage numbers,
  a fuzzer for each new parser, a golden image and an accessibility snapshot for
  each component, and the gates `deps`, `licenses` and `abi`) are targets. This
  record does not make them mandatory for a change until their gates exist.
- A test does not use the wall clock, the network, or the time zone of the
  process, and does not sleep. The banned gate checks `sleep_for` in tests.

Test levels, against §19.1 and §4.1 T1 to T6:

| Level (§19.1) | State | Where | Missing |
|---|---|---|---|
| Unit | in place | `tests/unit/` (54 files, 20 targets) | Coverage is not measured against a threshold (T1). |
| Properties | partly | seeded random cases in `tests/unit/base-money-*` | No property-test layer and no generators shared by modules. Branch `property-tests` is not merged. |
| Fuzzing | partly | 14 targets (`tests/fuzz/`) | No target for the `.nac` parser, IR, SVG, URLs or deep links, because they are not in the repository. |
| Golden visual | missing | none | No golden images, no preview, no `nacar test` (T5). |
| Accessibility | missing | none | No accessibility snapshot (T5). |
| Interaction | missing | none | No `.nac` test blocks and no `nacar test` command. |
| ABI | in place | `tests/abi/` | Signature changes are not checked (ADR 0016). |
| Performance and energy | missing | none | No budget tests (T6) and no `nacar bench` command. |
| Sanitizers | in place | presets `asan`, `tsan`; CI job `sanitizers` | None. |
| Time | partly | probes set fixed `TZ` values (`tests/probes/CMakeLists.txt`); the Android runner passes the caller's `TZ`; `RULES.md` forbids depending on the process zone | No run under a random `TZ` (T2). Branch `random-tz` is not merged. |
| The gates themselves | in place for four gates | `tests/gates/` | Fixtures for the gates that are missing (ADR 0016). |

The CI matrix (§19.2) against the repository:

- Linux with GCC: `distributions`, debug preset.
- Linux with Clang: the `asan` and `tsan` presets only. The `clang-debug` preset is
  configured only for the `tidy` target. No Linux job runs the suite with Clang
  and without sanitizers.
- Windows with MSVC: `platforms.yml` (`windows-msvc-debug` and release).
- Windows with clang-cl: `platforms.yml` (`windows-clang-cl-debug`).
- macOS with AppleClang: `platforms.yml` (Xcode 26), without sanitizers.
- Android NDK on an emulator: `platforms.yml`, with the failures allowed by the
  expected list.
- iOS simulator: `platforms.yml`.
- A nightly device farm: not in the repository.

## Consequences

- A change that only adds code has tests at the unit level and, for parsers, at the
  fuzz level. A component change has no golden or accessibility check, because
  those levels are missing.
- Android and Wine failures are tolerated only when the failing test is on a list.
  A new failure on those platforms fails the job through the diff.
- `RULES.md` and §19.3 differ. `RULES.md` does not require coverage, a fuzzer for
  each new parser, golden images, accessibility snapshots, or the `deps`, `licenses`
  and `abi` gates. §19.3 does. The owner decides which list is binding.
- Test counts and durations are not recorded in this record. They change with each
  commit.

## Alternatives

- Argus-style baselines that only shrink (proposal §3.2). Rejected in §3.3 point 6
  for nacar, which starts at zero.
- Numeric coverage targets that are not measured. §4.1 T1 leaves them "se fija en
  F0". The `coverage` preset exists, and no threshold is set.

## Sources

- Proposal §3.2, §3.3 point 6, §4.1 (T1 to T6), §4.4, §19.1, §19.2, §19.3,
  §22 (budgets, referred to by T6), §28 item 12, Appendix C 0024.
- Repository files: [RULES.md](../../RULES.md) (Tests, Definition of done),
  `tests/`, `tests/fuzz/CMakeLists.txt`, `tests/unit/CMakeLists.txt`,
  `tests/probes/CMakeLists.txt`, `tests/abi/CMakeLists.txt`,
  `.github/workflows/ci.yml`, `.github/workflows/platforms.yml`,
  `.github/expected-failures/`, `docs/reference/fuzzing.md`,
  `docs/reference/platforms/windows.md`.
- Michael Nygard, "Documenting Architecture Decisions", 15 November 2011, which
  the proposal cites for the ADR format: https://cognitect.com/blog/2011/11/15/documenting-architecture-decisions
  (fetched; it describes the title, status, context, decision and consequences
  sections).
