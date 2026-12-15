# Windows

Targets: `mingw-x86_64-debug` and `mingw-x86_64-release` (cross-compiled from Linux with llvm-mingw, tests run under Wine), `windows-msvc-debug`, `windows-msvc-release` and `windows-clang-cl-debug` (native, on a Windows host with MSVC 2022 17.14 or later or clang-cl, as ADR 0004 requires).

## Status

- `mingw-x86_64-debug` configures and builds every target except those that need `src/base/time`: llvm-mingw's libc++ has no `std::chrono::time_zone`, so the time module waits for the time zone engine that replaces the chrono backend (ADR 0005). Under Wine, 601 of the 615 registered tests pass; the 14 others are the time, id, log and platform-check tests and probes that link the time module. Their names are listed in `.github/expected-failures/mingw-x86_64-debug.txt`, together with the two objects that fail to compile (`src/base/time/chrono-time-zone.cc` and `time-zone.cc`). The CI job fails if the failures differ from that list, in either direction, so P12 empties the list in the same commit that makes the time module build.
- libc++ in fast hardening mode traps without a message. Under Wine the bounds probe exits with 29, the low byte of `0xC000001D`; natively it is `0xC000001D`, or `0xC0000409` when the MSVC STL fails fast.
- The MSVC and clang-cl presets run in the `windows` job of `.github/workflows/platforms.yml` on GitHub's `windows-2025` runner (Visual Studio 18, MSVC 14.52). clang-cl must be the one Visual Studio ships: the MSVC 14.52 STL rejects clang older than 22 (error STL1000), and the runner's own LLVM in `C:\Program Files\LLVM` is older, so the job puts `VC\Tools\Llvm\x64\bin` first on `PATH` and stops if `clang-cl` resolves anywhere else.

## MSVC notes

- The MSVC STL counts `std::chrono::minutes`, `hours` and `days` in `int`; libstdc++ and libc++ use 64-bit counts. The supported range ends at 9999-12-31, about 4.2 billion minutes after the epoch, which does not fit in `int`. Code that adds hours or minutes to a date converts the date to `Instant` (milliseconds in `std::int64_t`) first.
- CMake's `execute_process` reports a Windows exception code as text: `Illegal instruction` for `0xC000001D` and `Exit code 0xc0000409` for a fast fail. A plain `abort()` without a fast fail exits with the number 3. The probe and hardening check scripts compare against those forms.
- In a Debug build the CRT opens a dialog for `abort()` and for STL assertions, and the dialog blocks a test until its timeout. Probe executables built with MSVC in Debug link `tests/probes/crt-reports-windows.cc`, which sends CRT reports to stderr instead.
- clang-cl reads `-Wall` as `/Wall`, which means `-Weverything`, so `nacar_apply_warnings` uses the MSVC flags for every compiler with the MSVC front end.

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
