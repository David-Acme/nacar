# 0016. Rulebook, compiler flags and gates

Status: Accepted, 2026-12-15 (owner).

## Context

The proposal sets the rules of nacar in §4: rule IDs for architecture (A1 to
A5), C++ (C1 to C16), `.nac` (L), tests (T1 to T6) and documentation (D), in
§4.1. It sets the compiler flags in §4.2, the clang-tidy baseline in §4.3 and
the gates in §4.4. §19.3 sets the definition of done. The proposal says each
rule has a gate, and that the rules live in `RULES.md` of at most 400 lines
(§4 introduction, §4.1 D).

This record covers Appendix C 0003. It relates to [ADR 0001](0001-clang-tidy-baseline.md),
which fixes the clang-tidy baseline. The rulebook in the repository is
`RULES.md`, 246 lines. The compiler flags are in `cmake/nacar-warnings.cmake`,
`cmake/nacar-hardening.cmake`, `cmake/nacar-release.cmake` and
`cmake/nacar-module.cmake`. The gates are the `nacar-gate` tool in
`tools/gates/` and some CMake and clang-tidy checks.

The proposal's gate names, and the state of each one on `wave3`, are in the
table under Consequences. The table was checked against the code and against
`.github/workflows/ci.yml` and `.github/workflows/platforms.yml`. It was not
checked against the brief for this record.

## Decision

- `RULES.md` is the rulebook. Each rule that can be checked by a tool must have
  a gate, or be marked as a review rule. The rulebook states this at its top.
- The compiler flags are the ones in §4.2 of the proposal, as implemented in
  the CMake files listed under Context. `NACAR_WERROR` is ON by default
  (`CMakeLists.txt`).
- The clang-tidy configuration is the baseline of ADR 0001, plus the exceptions
  that ADR 0002, ADR 0003 and ADR 0006 record.
- The gate tool runs four checks on the source tree: `comments`, `banned`,
  `layout` and `log-content`. Each has passing and failing fixtures under
  `tests/gates/`. CI runs them in the `gates` job.
- A gate in §4.4 that is not implemented is not described as done. Its state is
  in the table below.

## Consequences

Compiler flags and hardening, as they are in the repository:

- The GCC and Clang warning set matches §4.2. The MSVC set is `/permissive-`,
  `/W4`, `/utf-8` and `/Zc:__cplusplus`, with `/WX` when `NACAR_WERROR` is ON.
- Library targets get `-fno-exceptions -fno-rtti` (or `/EHs-c- /GR-` on MSVC)
  from `nacar_apply_no_exceptions` in `cmake/nacar-module.cmake`. The function is
  called by `nacar_module`, by `nacar_capi` and by `nacar-gate`. Unit tests,
  probes and fuzz targets do not get it.
- The hardening flags match §4.2 and `RULES.md` (section Hardening).
  `_FORTIFY_SOURCE=3` is added only in Release, RelWithDebInfo and MinSizeRel,
  and only without a sanitizer.
- Release presets use `-O2 -DNDEBUG` (`CMakePresets.json`, `release-base`).
  Release targets get `-ffunction-sections -fdata-sections`, and link with
  `--gc-sections` or `-dead_strip`. IPO is enabled when `check_ipo_supported`
  passes.
- `.clang-tidy` has the checks of §4.3, plus the options that ADR 0001 and the
  later ADRs record. §4.1 C5 mentions `readability-function-size` with a
  limit. That check is not configured. `readability-*` is enabled only for
  the checks listed in `.clang-tidy`.

Gate state against §4.4 (`wave3`, at edfe475):

| §4.4 gate | State | Where it is | What is missing |
|---|---|---|---|
| `build` | implemented in part | `CMakePresets.json`; `CMakeLists.txt` (`NACAR_WERROR`); CI jobs `distributions`, `sanitizers`, `platforms.yml` | No check of the minimum compiler versions (GCC 13, Clang 17, AppleClang 16, MSVC 19.4x and NDK r27 in §4.4; ADR 0004 sets NDK r30 and Xcode 26). CI uses the compilers of each image. |
| `test` | implemented | `ctest` in the CI jobs above | See [ADR 0021](0021-test-pyramid-and-done.md). |
| `sanitize` | implemented | presets `asan` and `tsan`; CI job `sanitizers` (archlinux, clang) | None for ASan and TSan. |
| `fuzz` | implemented | `nacar_fuzz_target` in `cmake/nacar-module.cmake`; 14 targets in `tests/fuzz/CMakeLists.txt`; CI job `fuzz` runs 60 s per target on pull requests and 3600 s on the nightly schedule | Parsers named in §19.1 that are not in the repository yet (`.nac`, IR, SVG, URLs) have no target. |
| `tidy` | implemented | `tidy` target at the end of `CMakeLists.txt`; CI job `gates` with LLVM 23.1.5 | None. |
| `format` | implemented | `cmake/nacar-check-format.cmake` (CI job `gates`); ctest `format` when clang-format 23 is found (`tests/gates/CMakeLists.txt`) | The other CI jobs exclude `format` with `-E ^format$`. |
| `comments` | implemented | `nacar-gate comments` (`tools/gates/comments-gate.cc`); fixtures in `tests/gates/comments/` | None for the rule as written. |
| `banned` | implemented in part | `nacar-gate banned` (`tools/gates/banned-gate.cc`); fixtures in `tests/gates/banned/` | Not checked: `std::format` and `<format>` (§7.11, §4.1 C11), `detach()` (§7.11), and `[[nodiscard]]` on functions (§4.1 C16). For C16 `.clang-tidy` disables `modernize-use-nodiscard`, and no other check exists. |
| `includes` | implemented in part | `misc-include-cleaner` in `.clang-tidy`, run by the `tidy` target | No separate IWYU run. `windows.h` is ignored by the check (`IgnoreHeaders`). |
| `layout` | implemented in part | `nacar-gate layout` (`tools/gates/layout-gate.cc`); fixtures in `tests/gates/layout/` | §4.1 A2 and A4 (feature cuts, composition in `app/`) apply to apps, and no app exists yet. |
| `deps` | missing | none in `wave3` | §4.1 A1 and A3: no check of the CMake dependency direction. Branch `deps-gate` (74b819c) is not merged. |
| `abi` | implemented in part | ctest `abi-symbols` in `tests/abi/CMakeLists.txt`, with `cmake/nacar-check-abi.cmake` | The check compares names only: exports against `abi/nacar.symbols`, and `NACAR_API` declarations against the same list. §4.4 says a changed signature also fails. No signature check exists. |
| `licenses` | missing | none in `wave3` | See [ADR 0014](0014-mit-licence.md). Branch `licenses-gate` (ec5ca9f) is not merged. |
| `size` / `perf` | missing | none | No size budget and no benchmark target. `nacar bench` does not exist. |
| `coverage` | implemented in part | preset `coverage` with `NACAR_COVERAGE` in `CMakeLists.txt` | No threshold check (T1 asks for 90 % lines and 80 % branches). Branch `coverage-gate` (cbde695) is not merged. |
| `gates-test` | implemented for the four gate tool checks | `tests/gates/` with ctest names `gate-*-pass` and `gate-*-fail` | No fixtures for the gates that are missing. |

`RULES.md` marks one rule as review: the `.nac` component names, in the naming
table. Other rules have no gate and no review mark. Examples are `[[nodiscard]]`
on functions, `std::format` and `detach()`.

The `tidy` gate and the `format` check run in CI only in the `gates` job.
`ci.yml` builds the debug preset with GCC in six distribution containers, and
runs the `asan` and `tsan` presets with Clang on archlinux.

## Alternatives

- A baseline file that only shrinks, as Argus uses (proposal §3.2). The proposal
  rejects it for nacar: it starts at zero diagnostics (§3.3 point 6).
- Only `-Wall -Wextra`, as Argus uses (proposal §3.3 point 7). The proposal
  rejects it: nacar uses the full warning set with `-Werror`.

## Sources

- Proposal §3.2, §3.3 points 6 and 7, §4 (introduction), §4.1, §4.2, §4.3, §4.4,
  §19.3, Appendix C 0003.
- Repository files: [RULES.md](../../RULES.md), [CMakeLists.txt](../../CMakeLists.txt),
  `CMakePresets.json`, `.clang-tidy`, `.clang-format`, `cmake/`, `tools/gates/`,
  `tests/gates/`, `tests/fuzz/CMakeLists.txt`, `.github/workflows/ci.yml`,
  `.github/workflows/platforms.yml`.
- Checks run for this record: the four gate commands passed on the worktree, and
  the compile commands of the debug configuration were read (see the report).
