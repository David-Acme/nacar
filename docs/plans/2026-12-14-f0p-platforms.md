# F0-P Platform Support Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make the F0-A code base build, pass its tests and ship on Linux (main distributions plus a portable AppImage), Android, Windows, macOS and iOS, with a platform model that admits more platforms later.

**Architecture:** `cmake/nacar-platform.cmake` maps the CMake system to `NACAR_PLATFORM` and picks `<stem>-<suffix>.cc` files along a suffix search order (0004). Time zones move to an own TZif engine fed by one data source per platform (0005). Tests that cross a process boundary become CTest probes so they run natively, under Wine and on the Android emulator. GitHub Actions runs the real Windows, macOS and iOS builds.

**Tech Stack:** as F0-A, plus fast_float (number parsing), Android NDK r30, llvm-mingw 20261202, Wine 11.23, zig 0.17.1 (Darwin header checks), Docker images of the Linux distributions, appimagetool, GitHub Actions.

**Status:** F0 closed with "go" by the owner on 2026-12-15.

**Spec:** `docs/decisions/0004-platform-support.md`, `docs/decisions/0005-time-zones-per-platform.md`, `RULES.md`, and the F0-A plan's Global Constraints.

## Global Constraints

- Every F0-A Global Constraint still holds (C++20, no exceptions or RTTI in libraries, warnings as errors, zero clang-tidy diagnostics, clang-format, no comments, no `NOLINT`, no `[[nodiscard]]` on functions, naming, `Result` errors, the banned list, parameter structs).
- Platform code lives only in `<stem>-<suffix>.cc` files with suffix `linux`, `android`, `posix`, `apple`, `macos`, `ios` or `windows`, chosen by `nacar_platform_source`. No `#if` on platform macros. System headers only in those files.
- Unit tests contain no POSIX or Win32 calls (`fork`, `pipe`, `dup2`, `getpid`, `geteuid`, `<unistd.h>`, `<sys/wait.h>`, `<windows.h>`).
- New dependencies need the auditor. Approved for this plan: fast_float (base-text only), the platform system libraries named in 0004 and 0005 (`bcrypt`, `liblog`, CoreFoundation, libSystem).
- Toolchains outside the repository are read-only inputs at `~/.local/share/nacar-toolchains/`: `llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64/`, `wine-11.23-amd64-wow64/` with `WINEPREFIX=~/.local/share/nacar-toolchains/wineprefix`, `zig-x86_64-linux-0.17.1/`. Android SDK at `~/Android/Sdk` (NDK `ndk/30.0.16248370`), read-only.
- One shared Android emulator runs for everyone: serial `emulator-5580` (x86_64, API 35). Never start, stop or wipe an emulator, and never touch AVD files. Push only under `/data/local/tmp/nacar-<task>/`.
- Docker: only `docker run --rm` with images you pull for this plan and containers you name `nacar-<task>-*`. Never stop, remove or inspect other containers or images.

## Review Focus

1. A zone name used as a file path: `../../etc/passwd`, `/abs`, `a//b`, empty, NUL bytes, very long names. Must be rejected before any file access. Owned by P10.
2. Malformed TZif and packed tzdata: truncated headers, counts that overflow the buffer, transition times out of order, type indexes out of range, footer missing or garbage, version 1 data only. Must fail with a `Result`, never read out of bounds. Owned by P2a, P2b (fuzzed).
3. Local times in a gap or a fold past the last transition, where only the POSIX footer rule decides (for example `America/New_York` in 2040, and southern-hemisphere rules like `America/Santiago` whose DST spans the year end). Owned by P2a, P2b.
4. A process-level check that passes for the wrong reason: a death probe that exits 1 because it failed to start, or an emulator wrapper that loses the exit code. Owned by P3, P4.
5. Behaviour that differs by line ending or encoding on Windows: stderr bytes (`\n` becomes `\r\n` in text mode), UTF-8 zone names and paths. Owned by P3, P11, P10.

## Process (every implementer)

- Work only in your worktree `../nacar-wt/<task>` on branch `<task>`. Never touch other worktrees or the main checkout. No `sudo`, no global installs, never change git config. Do not spawn subagents.
- Research on the internet whenever something is ambiguous; cite what you used in your report.
- Build only your targets: `-j 4` at most for builds and tests. Never build all presets at once.
- Conan: `build/conan-debug` and `build/conan-release` are symlinks to the main checkout; never write through them. A task that changes `conanfile.txt` or needs a new host profile replaces the symlinks in its own worktree with real folders and runs `conan install` there.
- Commit small and often (conventional commits). Every commit message ends with the `Co-Authored-By:` and `Claude-Session:` lines your environment gives you. Stage files by name. Never commit `build/`.
- Before reporting, run and paste: `debug`, `clang-debug` and `asan` builds and tests of your targets; `clang-tidy --quiet -p build/clang-debug <your .cc files>` with zero output (platform files of other platforms excepted, compile-check them instead as your task says); `clang-format --dry-run -Werror <your files>`; the three gates `build/debug/tools/gates/nacar-gate {comments,banned,layout} .` with exit 0.
- Coverage of your new portable code: lines at least 95%, every missed branch explained. Platform files are covered by running the suite on their platform.
- Mutation self-check on parsers and arithmetic: break a condition, confirm a test fails, revert.
- Report with evidence: file list, commands, real output, what you could not do.

## Interfaces fixed by this plan

- CMake (P1): `NACAR_PLATFORM` (`linux|android|macos|ios|windows`), `NACAR_PLATFORM_SUFFIXES` (search order list), `nacar_platform_source(<out-var> <stem>)` called from a module's `CMakeLists.txt`, resolving relative to `CMAKE_CURRENT_SOURCE_DIR`.
- Presets (P4): `android-x86_64-debug`, `android-x86_64-release`, `android-arm64-release`, `mingw-x86_64-debug`, `mingw-x86_64-release`, `windows-msvc-debug`, `windows-msvc-release`, `windows-clang-cl-debug`, `macos-debug`, `macos-release`, `ios-simulator-debug`, `ios-arm64-release`. Conan host profiles in `conan/profiles/<name>`; Conan output in `build/conan-<preset>`.
- Emulator runners (P4): `cmake/nacar-run-android.cmake`, `cmake/nacar-run-wine.cmake`, `cmake/nacar-run-ios-simulator.cmake`, used as `CMAKE_CROSSCOMPILING_EMULATOR` = `${CMAKE_COMMAND};-P;<runner>;--`. Each forwards the program's exit code with `cmake_language(EXIT <code>)` (CMake 3.29+).
- Probes (P3): `nacar_probe_test(NAME <n> SOURCES ... DEPENDS ... SCENARIOS <s>... EXPECT abort|stderr-matches-stdout)` in `cmake/nacar-module.cmake`.
- Time zones, private namespace `nacar::tz_detail` in `src/base/time/`:
  - P2a: `struct ZoneOffset { std::int32_t utcOffsetSeconds; bool isDst; };` `Result<PosixTzRule> parsePosixTz(std::string_view)`, `ZoneOffset offsetAt(const PosixTzRule&, std::int64_t utcSeconds)`, `std::optional<std::int64_t> nextTransition(const PosixTzRule&, std::int64_t utcSeconds)` (first UTC second strictly after the argument where the offset changes). Error `time_errors::INVALID_TZ_RULE` (`time.invalid-tz-rule`).
  - P2b: `Result<TzifData> parseTzif(std::span<const std::uint8_t>)`, `Result<PackedTzdata> parsePackedTzdata(std::span<const std::uint8_t>)`, `std::optional<std::span<const std::uint8_t>> findZone(const PackedTzdata&, std::string_view name)`, `class TzifTimeZone final : public TimeZone` with `static Result<std::unique_ptr<TzifTimeZone>> create(std::string name, std::span<const std::uint8_t> tzif)`. Errors `INVALID_TZIF`, `INVALID_PACKED_TZDATA`.
  - P10: `Result<std::vector<std::uint8_t>> loadZoneData(std::string_view ianaName)`, `Result<std::string> currentZoneName()` (one implementation per platform in `tz-source-<suffix>.cc`), `bool isValidZoneName(std::string_view)`, `std::span<const std::uint8_t> bundledTzdata()`. Errors `TZDATA_UNAVAILABLE`, `INVALID_TIME_ZONE_NAME`.

---

## Wave 1 (starts now)

### Task P1: Platform layer in CMake (`p1-platform`)

**Files:** create `cmake/nacar-platform.cmake`, `tests/cmake/` (platform selection tests); modify `CMakeLists.txt`, `cmake/nacar-hardening.cmake`, `cmake/nacar-release.cmake`, `cmake/nacar-hardening-check.cmake`, `cmake/nacar-module.cmake` (one call line per function), `src/base/id/CMakeLists.txt`, `RULES.md` (platform bullet), `tests/CMakeLists.txt`.

- [ ] `nacar-platform.cmake` with the table of 0004; unknown system → `FATAL_ERROR "nacar does not support CMAKE_SYSTEM_NAME '<name>'"`. `nacar_platform_source` walks `NACAR_PLATFORM_SUFFIXES`; none found → `FATAL_ERROR` naming stem, platform and expected file.
- [ ] `nacar_apply_platform(<target>)`: on Windows defines `WIN32_LEAN_AND_MEAN`, `NOMINMAX`, `UNICODE`, `_UNICODE`; called from `nacar_module`, `nacar_unit_test` and the runtime library.
- [ ] Hardening and release flags per object format exactly as the 0004 table (ELF, Mach-O, PE clang-cl/MSVC, PE MinGW). `nacar-hardening-check.cmake` accepts the libstdc++, libc++ and MSVC STL assertion messages.
- [ ] `src/base/id/CMakeLists.txt` uses `nacar_platform_source(NACAR_SECURE_RANDOM_SOURCE secure-random)`.
- [ ] Tests (`ctest -R platform-`): `cmake -P` scripts that include `nacar-platform.cmake` with a fake system name and a temp directory of files and check the chosen file for each of the five platforms, the `FATAL_ERROR` for an unknown system and for a missing file, and that Android picks `-android` over `-linux` when both exist.
- [ ] Compile check: configure the `mingw-x86_64` toolchain by hand (llvm-mingw, `-DCMAKE_SYSTEM_NAME=Windows`) and the NDK toolchain, and paste that configuration reaches the expected `FATAL_ERROR`s or succeeds; P4 owns the real presets.

### Task P2a: POSIX TZ rules (`p2a-posix-tz`)

**Files:** create `src/base/time/posix-tz.hxx`, `src/base/time/posix-tz.cc`, `tests/unit/base-time-posix-tz-test.cc`, `tests/fuzz/base-time-posix-tz-fuzz.cc`; modify `src/base/time/CMakeLists.txt`, `include/nacar/base/time/time-errors.hxx` (add `INVALID_TZ_RULE` only), `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`.

- [ ] Parse the POSIX TZ string as RFC 9636 §3.3 extends it: `std offset [dst [offset] [,start[/time],end[/time]]]`, quoted `<+03>` names, hours up to 167 in rule times (TZif v3), `Jn`, `n`, `Mm.w.d` dates, negative transition times. Reject everything else with `INVALID_TZ_RULE`.
- [ ] `offsetAt` and `nextTransition` exact for years 1 to 9999, including rules whose DST period crosses the year end (southern hemisphere) and permanent DST (`EST5EDT,0/0,J365/25`).
- [ ] Tests: at least the rules of `America/New_York`, `Europe/London`, `Australia/Sydney`, `America/Santiago`, `Pacific/Chatham` (45-minute offsets), `Asia/Tehran` (no DST now), each checked at both transitions of three different years and at instants one second either side; every reject path. Fuzz target runs 30 s in the `fuzz` preset.

### Task P2b: TZif parser, packed tzdata and the TzifTimeZone engine (`p2b-tzif`)

**Files:** create `src/base/time/tzif.hxx`, `tzif.cc`, `packed-tzdata.hxx`, `packed-tzdata.cc`, `tzif-time-zone.hxx`, `tzif-time-zone.cc`, `tests/unit/base-time-tzif-test.cc`, `tests/unit/base-time-tzif-zone-test.cc`, `tests/unit/base-time-tzif-oracle-test.cc`, `tests/fuzz/base-time-tzif-fuzz.cc`, `tests/fuzz/base-time-packed-tzdata-fuzz.cc`; modify `src/base/time/CMakeLists.txt`, `include/nacar/base/time/time-errors.hxx` (add `INVALID_TZIF`, `INVALID_PACKED_TZDATA` only), `tests/unit/CMakeLists.txt`, `tests/fuzz/CMakeLists.txt`.

- [ ] TZif v1 to v4 per RFC 9636: use the 64-bit body when version ≥ 2, validate every count against the buffer, ascending transition times, type indexes in range, footer between newlines. Android packed format per 0005: 12-byte version, three `int32` big-endian offsets, 52-byte entries (`char[40]` name, `int32` start, length, unused), entries sorted by name, every blob inside the file.
- [ ] `TzifTimeZone` implements every `TimeZone` method with the same results and errors as the current `ChronoTimeZone` (read it): transitions from the body, then the footer rule from P2a for later instants. Merge branch `p2a-posix-tz` into yours once it reports done; until then code against the interface above.
- [ ] Oracle test, built only when `NACAR_PLATFORM` is `linux` and the library is libstdc++: for every zone in `/usr/share/zoneinfo/tzdata.zi`'s zone list, read the TZif file directly and compare `offsetAt`, `dateOf`, `timeOf`, `toInstant` (all three ambiguities) and `startOfDay` with `ChronoTimeZone` over at least 1,000,000 queries spread over 1900–2100 with extra density around each transition.
- [ ] Malformed-input tests for every check above; both fuzz targets run 30 s.

### Task P3: Portable process-level tests (`p3-probes`)

**Files:** create `cmake/nacar-check-probe.cmake`, `tests/probes/` (probe sources and `CMakeLists.txt`); modify `cmake/nacar-module.cmake` (add `nacar_probe_test`), `tests/CMakeLists.txt`, `tests/unit/base-id-secure-random-test.cc`, `tests/unit/base-id-uuid7-test.cc`, `tests/unit/base-async-scope-test.cc`, `tests/unit/base-async-task-test.cc`, `tests/unit/base-log-test.cc`, `tests/unit/tools-file-tree-test.cc`, `tests/unit/tools-tree-gate-test.cc`, `tests/unit/CMakeLists.txt`, `RULES.md` (Tests section).

- [ ] Move every `fork` death scenario into probe scenarios with `EXPECT abort`: the check script runs the probe through the target's emulator if one is set, and passes only on abnormal termination (a signal on POSIX, exit code 3 or `0xC0000409` on Windows, the runner's forwarded code on Android). A probe that cannot start, or exits 0 or 1, fails the test.
- [ ] Replace the `pipe`/`dup2` StderrSink test with an `EXPECT stderr-matches-stdout` probe: it prints `formatRecord(record)` to stdout and writes the record through `StderrSink`; the script compares the two streams byte for byte.
- [ ] Replace `getpid`/`geteuid` in the tools tests with portable code (unique scratch names from `std::random_device`; the unreadable-directory case runs only where permissions exist, selected by the probe or by CMake, not by `#if`).
- [ ] Each probe also has a scenario that must not abort, proving the probe itself runs (its test expects exit 0).
- [ ] Prove the scripts on Linux natively and under Wine with a hand-configured llvm-mingw build of the probes (P4 owns the presets); paste both runs.

### Task P4: Cross toolchains, presets and emulator runners (`p4-cross`)

**Files:** modify `CMakePresets.json`; create `conan/profiles/*`, `cmake/nacar-run-android.cmake`, `cmake/nacar-run-wine.cmake`, `cmake/nacar-run-ios-simulator.cmake`, `docs/reference/platforms/building.md`, `docs/reference/platforms/android.md`, `docs/reference/platforms/windows.md`, `docs/reference/platforms/apple.md`.

- [ ] The twelve presets of the interface list. Host-only presets carry a `condition` on `hostSystemName`. Toolchain locations come from environment variables with documented defaults: `NACAR_ANDROID_NDK`, `NACAR_LLVM_MINGW`, `NACAR_WINE`.
- [ ] Conan host profiles for every preset family; run `conan install` for `android-x86_64-debug` and `mingw-x86_64-debug` (fmt, utf8proc, Catch2, tl-expected and fast_float once P6 lands) into `build/conan-<preset>`.
- [ ] Runners: Android pushes the program and its arguments' files to `/data/local/tmp/nacar-<id>/`, sets `TMPDIR` there, runs it through `adb -s ${NACAR_ANDROID_SERIAL}` and recovers the exit code from an `echo NACAR_RC=$?` suffix; Wine rewrites absolute path arguments to `Z:` paths (Catch2 issue 3251) and forwards the exit code; the iOS simulator runner uses `xcrun simctl spawn` on the booted device. Catch2 discovery uses `DISCOVERY_MODE PRE_TEST` when cross compiling.
- [ ] Acceptance: `android-x86_64-debug` and `mingw-x86_64-debug` configure, build every target that compiles today, and run their tests on `emulator-5580` and under Wine. Paste the pass/fail list; failures caused by `get_tzdb`, `secure-random` or `fork` are expected until P2–P10 land and must be named as such.

### Task P5: C ABI on every platform (`p5-abi`)

**Files:** modify `src/capi/CMakeLists.txt`, `cmake/nacar-check-abi.cmake`, `tests/abi/CMakeLists.txt`; create `cmake/nacar-export-list.cmake`; delete `abi/nacar-linux.map` once it is generated.

- [ ] Generate the export file from `abi/nacar.symbols` at configure time as 0004 says (ELF version script, Mach-O `_`-prefixed list, nothing for PE). Remove the Linux-only `FATAL_ERROR`.
- [ ] `nacar-check-abi.cmake` picks the reader by format (`nm -D --defined-only`, `nm -gU`, `llvm-readobj --coff-exports`) and compares with the list; the C ABI test runs everywhere, the Rust test only when cargo exists and the build is not cross compiling.
- [ ] Prove the PE path with a hand-configured llvm-mingw build of `libnacar.dll` and the Mach-O path by linking `libnacar.dylib` with zig (`-target aarch64-macos.13.3`) and reading it with `llvm-nm -gU`.

### Task P6: Portable number parsing (`p6-number`)

**Files:** modify `conanfile.txt`, `include/nacar/base/text/number.hxx`, `src/base/text/CMakeLists.txt`; create `src/base/text/number.cc`; modify `tests/unit/base-text-number-test.cc`.

- [ ] Floating-point `toNumber<float|double>` parses with fast_float (`fast_float::from_chars`, general format, no locale) in `number.cc`; the header keeps the integral path on `std::from_chars` and exposes no fast_float type. Results must equal the current ones for every existing test.
- [ ] Add tests for subnormals, `1e308`/`1e309`, `-0.0`, hex input rejected, leading `+` rejected, `inf`/`nan` rejected, 800-digit mantissas.
- [ ] Compile-check every `src/` and `include/` file of the base layer for `aarch64-macos.13.3` with zig (`zig c++ -std=c++20 -fsyntax-only` with the Conan include paths) and list what fails; fix what belongs to number parsing, report the rest.

### Task P7: Linux distributions and the AppImage (`p7-linux`)

**Files:** create `examples/platform-check/` (a console program and its `CMakeLists.txt`), `packaging/linux/appimage/` (desktop file, icon, recipe as a CMake script), `docs/reference/platforms/linux.md`; modify `CMakeLists.txt` (add `examples` behind `NACAR_BUILD_EXAMPLES`, default ON), `README.md` (requirements).

- [ ] `nacar-platform-check` prints one `key=value` line each for nacar version, platform, compiler, standard library, current zone name, the current UTC instant and a UUIDv7 that must parse back (its generation reads the secure random source, so an example needs no private API), then exits 0; any failure prints the error and exits 1.
- [ ] In Docker, build `debug` and `release` and run all tests on `ubuntu:24.04`, `debian:13`, `fedora:43`, `archlinux:latest` and `opensuse/tumbleweed`, installing each distribution's own compilers, CMake, Ninja and Conan (pip in a venv). Measure the oldest GCC and Clang that pass and write that floor in `README.md` and `linux.md`. Fix portability problems you find in code you own; report the rest with file and line.
- [ ] Build `nacar-platform-check` and `libnacar.so` on `quay.io/pypa/manylinux_2_28_x86_64` with its newest gcc-toolset and a static libstdc++, package an AppImage with appimagetool (download it with a checksum into `~/.local/share/nacar-toolchains/`), and run it with `--appimage-extract-and-run` in each of the five containers plus `rockylinux:9` and `debian:12`. Paste every run.

### Task P8: Continuous integration (`p8-ci`)

**Files:** create `.github/workflows/ci.yml`, `.github/workflows/platforms.yml`, `.github/dependabot.yml`.

- [ ] `ci.yml` on push and pull request: gates, clang-format and clang-tidy; the five-distribution matrix (containers, `debug` build and tests); `asan` and `tsan` on Arch; the AppImage job on manylinux_2_28 uploading the AppImage as an artifact.
- [ ] `platforms.yml` on push and pull request: Android (`android-x86_64-debug` on an emulator with KVM), MinGW cross plus Wine, Windows MSVC and clang-cl presets on `windows-2025`, macOS presets on `macos-15` with Xcode 26 selected, iOS simulator tests, iOS device build.
- [ ] Pin every third-party action to a full commit SHA with the version in the step name; cache Conan packages per job; least-privilege `permissions: contents: read`.
- [ ] Validate every workflow with `actionlint` (download a release with checksum into `~/.local/share/nacar-toolchains/`) and paste the clean run. Jobs that need P2–P11 may fail until those land; list them.

## Wave 2 (after P1 is on main)

### Task P9: Secure random on Apple and Windows (`p9-random`)

**Files:** create `src/base/id/secure-random-apple.cc`, `src/base/id/secure-random-windows.cc`; modify `src/base/id/CMakeLists.txt` (link `bcrypt` on Windows).

- [ ] Apple: `CCRandomGenerateBytes`; Windows: `BCryptGenRandom(nullptr, ..., BCRYPT_USE_SYSTEM_PREFERRED_RNG)` in chunks that fit `ULONG`. Both report through the existing `RandomRead`/`fillRandom` contract so a failure aborts as on Linux.
- [ ] Android uses `secure-random-linux.cc` through the suffix order; prove it on `emulator-5580`. Prove Windows under Wine and the Apple file with a zig compile check (CommonCrypto is in zig's Darwin headers); CI proves both natively.

### Task P10: Time-zone data sources and the bundled tzdata (`p10-tz-source`)

**Files:** create `src/base/time/tz-source.hxx`, `tz-source.cc`, `tz-source-linux.cc`, `tz-source-android.cc`, `tz-source-apple.cc`, `tz-source-windows.cc`, `tz-source-bundled.cc`, `src/base/time/tzdata/` (pinned IANA release, the packed bundle and its CLDR `windowsZones` table), `tools/tzpack/` (host tool that packs a zic output tree), `tests/unit/base-time-tz-source-test.cc`; modify `src/base/time/CMakeLists.txt`, `include/nacar/base/time/time-errors.hxx` (add `TZDATA_UNAVAILABLE`, `INVALID_TIME_ZONE_NAME` only), `tests/unit/CMakeLists.txt`.

- [ ] Sources exactly as the 0005 table; zone names validated by `isValidZoneName` before any path is built. `NACAR_TZDATA_SOURCE` (`system` or `bundled`, default `bundled` on Windows and as fallback on Apple, `system` elsewhere) selects the bundled source on any platform so Linux tests it.
- [ ] The bundle: download a pinned IANA `tzdata` release with its checksum, compile it with `zic`, pack it with `tools/tzpack` into the Android format, commit the packed file; CMake embeds it with `file(READ ... HEX)`. A `nacar-tzdata-update` target redoes all of it.
- [ ] Tests on Linux for both sources, the name validator (Review Focus 1), `TZ` overrides, a missing `/etc/localtime`; Android source proven on `emulator-5580`; Windows source under Wine with `TZ` unset (the `windowsZones` mapping) and set. zig has no CoreFoundation headers, so the Apple source is proven only in CI.

### Task P11: Platform log sinks (`p11-log-sink`)

**Files:** create `src/base/log/platform-sink-linux.cc`, `platform-sink-android.cc`, `platform-sink-apple.cc`, `platform-sink-windows.cc`; modify `include/nacar/base/log/log.hxx` (declare `PlatformSink`), `src/base/log/log.cc` (default sink), `src/base/log/CMakeLists.txt`, `tests/unit/base-log-test.cc`.

- [ ] `PlatformSink` writes one record per call: stderr on Linux, `__android_log_write` with tag `nacar` and the mapped priority on Android, `os_log_with_type` with a `%{public}s` format on Apple, `OutputDebugStringW` plus stderr on Windows. The default sink becomes `PlatformSink`; `StderrSink` stays.
- [ ] Prove Android with `adb logcat -d -s nacar` on `emulator-5580` and Windows under Wine. zig has no `os/log.h`, so the Apple sink is proven only in CI.

## Wave 3 (after P2a, P2b and P10 are on main)

### Task P12: Switch `TimeZone` to the TZif engine (`p12-tz-switch`)

**Files:** modify `src/base/time/time-zone.cc`, `src/base/time/CMakeLists.txt`; move `chrono-time-zone.*` under `tests/` as the oracle; modify `docs/reference/base/time.md`.

- [ ] `findTimeZone` loads through `loadZoneData` (system or bundled, following links in the packed index), `systemTimeZone` uses `currentZoneName` and falls back to UTC with a logged warning when it fails, never terminating. No `get_tzdb` or `current_zone` remains in `src/`.
- [ ] The whole suite passes on Linux natively, on `emulator-5580`, under Wine, and in CI on macOS, iOS and Windows.

---

## Auditor validation (per task, before merge)

1. Read every line of the diff against this plan, 0004, 0005 and RULES.md.
2. Rebuild from scratch in an audit worktree on all seven Linux presets; run the task's cross presets on the emulator and under Wine where they apply.
3. clang-tidy zero, clang-format clean, the three gates.
4. Write adversarial tests the implementer did not write and run them; own mutants on parsers.
5. Merge with `--no-ff` when everything is green, push `main`, and watch CI.
