# Windows

Targets: `mingw-x86_64-debug` and `mingw-x86_64-release` (cross-compiled from Linux with llvm-mingw, tests run under Wine), `windows-msvc-debug`, `windows-msvc-release` and `windows-clang-cl-debug` (native, on a Windows host with MSVC 2022 17.14 or later or clang-cl, as ADR 0004 requires). `windows-msvc-debug` and `windows-msvc-release` also run natively on arm64 (`conan/profiles/windows-msvc-arm64`) on a `windows-11-arm` host.

## Status

- `mingw-x86_64-debug` configures and builds every target with no warnings, and under Wine all registered tests pass (`100% tests passed, 0 tests failed`). Four tests report "Skipped" because Wine does not enforce read permission, and ctest counts a skip as passed: two in `tools-tzpack`, one in `tools-file-tree` and one in `tools-tree-gate`. `.github/expected-failures/mingw-x86_64-debug.txt` is empty. The time module builds on MinGW because `TimeZone` reads zones with the TZif engine instead of `std::chrono::time_zone`, which llvm-mingw's libc++ lacks (ADR 0005).
- `mingw-x86_64-release` builds and runs the same suite under Wine. `.github/expected-failures/mingw-x86_64-release.txt` is empty, like the debug file.
- libc++ in fast hardening mode traps without a message. Under Wine the bounds probe exits with 29, the low byte of `0xC000001D`; natively it is `0xC000001D`, or `0xC0000409` when the MSVC STL fails fast.
- The MSVC and clang-cl presets run in the `windows` job of `.github/workflows/platforms.yml` on GitHub's `windows-2025` runner (Visual Studio 18, MSVC 14.52). clang-cl must be the one Visual Studio ships: the MSVC 14.52 STL rejects clang older than 22 (error STL1000), and the runner's own LLVM in `C:\Program Files\LLVM` is older, so the job puts `VC\Tools\Llvm\x64\bin` first on `PATH` and stops if `clang-cl` resolves anywhere else.
- The arm64 MSVC presets run in the same `windows` job on `windows-11-arm` (`TARGET_ARCH=arm64`). The job picks the Visual Studio install that has `Microsoft.VisualStudio.Component.VC.Tools.ARM64` and enters that install's developer environment for arm64. The runner-images readme for `windows-11-arm` (`images/windows/Windows11-Arm64-Readme.md`) lists Visual Studio 2022 Enterprise 17.14 with the ARM64 tools, LLVM 22.1.8, Python 3.13, CMake 4.4.4, Ninja 1.13.2, Chocolatey and Rust 1.99. GitHub has said the label moves to Visual Studio 2026; the job does not depend on the version. clang-cl is not run on arm64. The ABI test looks for `llvm-readobj` in `VC\Tools\Llvm\ARM64\bin` on an ARM64 host, then in `VC\Tools\Llvm\x64\bin`, then on `PATH`. Whether Visual Studio ships the ARM64 folder was not checked. The arm64 jobs are proven only in CI.

## MSVC notes

- The MSVC STL counts `std::chrono::minutes`, `hours` and `days` in `int`; libstdc++ and libc++ use 64-bit counts. The supported range ends at 9999-12-31, about 4.2 billion minutes after the epoch, which does not fit in `int`. Code that adds hours or minutes to a date converts the date to `Instant` (milliseconds in `std::int64_t`) first.
- CMake's `execute_process` reports a Windows exception code as text: `Illegal instruction` for `0xC000001D` and `Exit code 0xc0000409` for a fast fail. A plain `abort()` without a fast fail exits with the number 3. The probe and hardening check scripts compare against those forms.
- In a Debug build the CRT opens a dialog for `abort()` and for STL assertions, and the dialog blocks a test until its timeout. Probe executables built with MSVC in Debug link `tests/probes/crt-reports-windows.cc`, which sends CRT reports to stderr instead.
- clang-cl reads `-Wall` as `/Wall`, which means `-Weverything`, so `nacar_apply_warnings` uses the MSVC flags for every compiler with the MSVC front end.

## Time zone errors

- With `TZ` unset, the zone name comes from `GetDynamicTimeZoneInformation`. An empty `TimeZoneKeyName` fails with `TZDATA_UNAVAILABLE` and the detail `GetDynamicTimeZoneInformation returned an empty time zone key`. It used to fail with `UNKNOWN_TIME_ZONE` and an empty detail.
- A `TZ` value that is not valid UTF-16 fails with `INVALID_TIME_ZONE_NAME` and the detail `TZ is not valid UTF-16`. It used to be read as unset, so the system zone was used instead.
- The name a Windows zone reports is the IANA name that CLDR `windowsZones.xml` maps the key to (ADR 0005).
- Tests: `nacar-test-base-time-tz-windows` (unit, run under Wine) covers the empty and unknown keys and the UTF-16 conversion of an environment value. The banned gate forbids environment writers everywhere, so no test sets `TZ` to an invalid value in a process; the conversion is tested directly. The probe `base-time-env` (run under Wine) covers the propagation to `loadZoneData` and `findSystemTimeZone`: it starts a child with `CreateProcessW` and a UTF-16 environment block whose `TZ` is a lone surrogate, and the child asserts `INVALID_TIME_ZONE_NAME` from both. The parent only builds the block for the new process and writes no environment.

## Toolchain

The MinGW profile `conan/profiles/mingw-x86_64` uses llvm-mingw 20261202 (UCRT, libc++, clang 23.1.7) through `NACAR_LLVM_MINGW`. Conan 2.30 accepts clang settings only up to 22, so the profile labels the compiler `compiler.version=22`. The label does not change the compiler that runs.

## Running the tests under Wine

The test presets call `cmake/nacar-run-wine.cmake` as `CMAKE_CROSSCOMPILING_EMULATOR`. The runner:

- starts Wine 11.23 with `WINEDEBUG=-all`, and removes `DISPLAY` and `WAYLAND_DISPLAY`, so it runs headless;
- rewrites each absolute path argument to a `Z:\...` path, because Wine maps the Linux root to `Z:`;
- puts the directories listed in `NACAR_WINE_LIBRARY_DIRS` on `WINEPATH` as `Z:\...` entries;
- exits with the program's code.

Wine reports the low 8 bits of the Windows exit code: 256 becomes 1, and a missing DLL (`0xC0000135`) becomes 53. The runner forwards the number unchanged.

## DLL loading and the static link decision

The MinGW test executables import `libc++.dll` and `libunwind.dll` from llvm-mingw. Those DLLs are not on the Wine search path. Putting their directory on `WINEPATH` did not fix it, so the MinGW presets link with `-static` (`CMAKE_EXE_LINKER_FLAGS` and `CMAKE_SHARED_LINKER_FLAGS`). A static test program imports only UCRT and kernel DLLs and runs under Wine. This is a test-run decision. Release packaging of `libnacar.dll` is a separate question and is not decided here.

On Windows every executable and DLL is written to `build/<preset>/bin`, so tests find `libnacar.dll` next to them. The `mingw-*` test presets also put that directory on `WINEPATH` through `NACAR_WINE_LIBRARY_DIRS`.

## Catch2 discovery under Wine

Catch2 3.16.1 is pinned. Discovery passes the listing path as two arguments, `--out <path>`. Catch2 issue #3251 (open at the time of writing) reports that on a Linux host the temporary path starts with `/`, and Catch2's argument parser then treats it as an option under Wine, so discovery fails. The reported affected versions are 3.15.2 through 3.16.1. Fix PR #3252 is open and not merged.

The runner avoids the problem: the absolute path becomes `Z:\...` before Wine starts, so the leading `/` never reaches the test program. This is a workaround in the runner, not a fix in Catch2; it should be removed once a Catch2 release contains the fix.

## Conan and llvm-mingw paths

`NACAR_LLVM_MINGW` defaults to `~/.local/share/nacar-toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64`. The profile writes the compiler paths as `tools.build:compiler_executables`, so the build does not depend on `PATH`.
