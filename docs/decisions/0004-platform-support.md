# 0004. Platform support: targets, platform files and verification

Status: Accepted, 2026-12-14.

## Context

nacar targets Windows, macOS, Linux, Android and iOS from one C++20 code base.
F0-A shipped Linux only: one platform file (`secure-random-linux.cc`), a Linux
version script for `libnacar`, ELF-only hardening flags, tests that call
`fork`, `pipe` and `dup2`, and time zones read through `std::chrono::get_tzdb`,
which does not exist on the Android NDK and is unusable on Apple at our minimum
versions (see 0005). This record fixes the platform model so that every later
module, plugin and host follows one pattern, and so that adding a platform is a
bounded, mechanical change.

## Decision

### Targets and floors

| Platform | Floor | Architectures | Toolchain |
|---|---|---|---|
| Linux | glibc 2.28 for portable binaries | x86_64, aarch64 | GCC or Clang with libstdc++ (floor measured by the distribution matrix) |
| Android | API 29 | arm64-v8a, x86_64 | NDK r30 or later (libc++ 21) |
| macOS | 13.3 | arm64, x86_64 | Xcode 26 or later |
| iOS | 16.3 | arm64 device, arm64 and x86_64 simulator | Xcode 26 or later |
| Windows | 10 version 1903 | x64, arm64 | MSVC 2022 17.14 or later, or clang-cl; llvm-mingw for cross builds and tests from Linux |

- The macOS and iOS floors come from the proposal (§28): floating-point
  formatting in Apple's libc++ needs macOS 13.3 and iOS 16.3. Xcode 26 is the
  first Xcode whose libc++ ships `std::jthread` and `<stop_token>` without
  `-fexperimental-library` (Xcode 26 release notes). NDK r27 has the same gap
  (libc++ 18), NDK r30 does not.
- Floating-point `std::from_chars` is unavailable on Apple below macOS and iOS
  26, so number parsing uses fast_float on every platform instead of the
  standard function. One code path keeps results identical everywhere.

### Platform identity

`cmake/nacar-platform.cmake` maps `CMAKE_SYSTEM_NAME` to `NACAR_PLATFORM`:

| `CMAKE_SYSTEM_NAME` | `NACAR_PLATFORM` | File suffix search order |
|---|---|---|
| `Linux` | `linux` | `linux`, `posix` |
| `Android` | `android` | `android`, `linux`, `posix` |
| `Darwin` | `macos` | `macos`, `apple`, `posix` |
| `iOS` | `ios` | `ios`, `apple`, `posix` |
| `Windows` | `windows` | `windows` |

Any other system name is a configure-time `FATAL_ERROR` that names the system.
The suffix order is data in one table: Android reuses Linux files unless it has
its own, iOS and macOS share `-apple` files, and code that only needs POSIX
lives in `-posix` files.

### Platform files

- A port is an interface in a platform-neutral header plus one implementation
  file per platform family: `<stem>-<suffix>.cc`. `nacar_platform_source(<var>
  <stem>)` walks the suffix order and returns the first file that exists. When
  none exists, configuration stops with a `FATAL_ERROR` that names the stem, the
  platform and the file to add.
- No `#if` on platform macros in sources. CMake picks files; the code inside a
  platform file is plain code for that platform.
- System headers (`<windows.h>`, `<CoreFoundation/CoreFoundation.h>`,
  `<android/log.h>`, `<unistd.h>`) appear only in platform files. On Windows,
  CMake defines `WIN32_LEAN_AND_MEAN`, `NOMINMAX` and `UNICODE` for every nacar
  target, because `<windows.h>` otherwise defines `min`, `max`, `ERROR` and
  `DELETE` as macros.
- UTF-16 (`wchar_t`, `u""`) is allowed only in `-windows.cc` files, where it
  meets the Win32 API. Strings everywhere else stay UTF-8 `std::string`.
- Objective-C++ (`.mm`) is reserved for `src/platform/{macos,ios}/` and
  `hosts/ios/` when those layers arrive. The base layer uses C APIs only
  (CoreFoundation, CommonCrypto, `os_log`).

### Ports in the base layer

| Port | Linux | Android | Apple | Windows |
|---|---|---|---|---|
| Secure random | `getrandom` | `getrandom` (bionic, API 28+) via the Linux file | `CCRandomGenerateBytes` | `BCryptGenRandom` with the system-preferred RNG |
| Time-zone data and current zone | see 0005 | see 0005 | see 0005 | see 0005 |
| Default log sink | stderr | `__android_log_write` | `os_log` | `OutputDebugStringW` and stderr |

The platform layer (`nacar::platform`: windows, input, clipboard, vsync), the
GPU backends and the mobile hosts follow the same pattern in
`src/platform/<platform>/`, `src/gpu/<api>/` and `hosts/{android,ios}/`.

### Shared library exports

`abi/nacar.symbols` is the single list of exported names. CMake generates the
per-platform export file from it at configure time: a version script for ELF
(Linux, Android), an `-exported_symbols_list` with `_`-prefixed names for
Mach-O, and nothing for PE, where `NACAR_API` already applies
`__declspec(dllexport)` and the linker exports nothing else. The ABI test reads
the exported names back with `nm` (ELF), `nm -gU` (Mach-O) or
`llvm-readobj --coff-exports` (PE) and compares them with the list.

### Hardening per object format

| Format | Compile | Link |
|---|---|---|
| ELF (Linux, Android) | `-fstack-protector-strong`, `-fstack-clash-protection`, CET or BTI by architecture, `_FORTIFY_SOURCE=3` in optimized builds | `-z relro -z now -z noexecstack` |
| Mach-O (Apple) | `-fstack-protector-strong`, libc++ hardening mode | `-dead_strip` in release |
| PE with clang-cl or MSVC | `/sdl`, `/guard:cf`, `_MSVC_STL_HARDENING=1` | `/guard:cf`, `/CETCOMPAT` on x64, `/OPT:REF /OPT:ICF` in release |
| PE with MinGW | `-fstack-protector-strong`, `-mguard=cf` | `--dynamicbase --nxcompat --high-entropy-va` |

The standard library assertions are on everywhere: `_GLIBCXX_ASSERTIONS` with
libstdc++, `_LIBCPP_HARDENING_MODE_FAST` with libc++, and
`_MSVC_STL_HARDENING` with the MSVC STL.

### Tests that cross a process boundary

Unit tests contain no `fork`, `pipe`, `dup2` or other POSIX calls. A behaviour
that ends the process (an `abort`) or that writes to a standard stream is
checked by CTest: a small probe executable runs the scenario, and a
`cmake -P` script checks the outcome (an abnormal exit, or the exact bytes on
stderr). CTest runs the probe through `CMAKE_CROSSCOMPILING_EMULATOR`, so the
same checks run natively, under Wine and on an Android emulator.

### Linux distributions

- Tested on every change: Ubuntu 24.04 LTS, Debian 13, Fedora (current
  release), Arch Linux and openSUSE Tumbleweed, each with its own compilers.
- Other glibc distributions are served by a portable build made on a glibc 2.28
  base (`manylinux_2_28`) with a statically linked libstdc++, shipped as an
  AppImage for programs and as a tarball for `libnacar`.
- musl distributions are a later target. The platform table needs no change for
  them; only a toolchain and a CI job.

### Where each platform is verified

| Platform | Locally on the development machine | In CI (GitHub Actions) |
|---|---|---|
| Linux | native presets, distribution containers, AppImage run in each container | distribution matrix, sanitizers, AppImage |
| Android | NDK build, tests on the x86_64 API 35 emulator | NDK build, tests on an emulator |
| Windows | llvm-mingw cross build, tests under Wine | MSVC and clang-cl on a Windows runner |
| macOS | compile check with zig of `-apple` files that use only libSystem headers (POSIX, CommonCrypto); zig has no CoreFoundation or `os/log.h` | Xcode build and tests on a macOS runner |
| iOS | same compile check as macOS | Xcode build, tests on the iOS simulator |

Wine is not Windows and an emulator is not a phone: CI on real runners is the
reference, and the nightly device runs of the proposal (§19.2) stay planned.

### Adding a platform

1. Add a row to the table in `cmake/nacar-platform.cmake` with its suffix
   search order.
2. Configure: each `FATAL_ERROR` names a port with no file for the new
   platform. Write those files.
3. Add the export file format and hardening row if the object format is new.
4. Add a toolchain preset, a Conan host profile and a CI job.

## Consequences

- Platform code is easy to find (`grep -- '-windows.cc'`) and the core has no
  platform conditionals to read around.
- Every port needs a file per family before a platform builds. The configure
  error makes the missing work explicit instead of failing at link time.
- Apple and Windows behaviour is proven in CI, not on the development machine;
  a red CI job blocks the merge the same way a local failure does.

## Sources

- Xcode 26 release notes (`std::jthread` and `<stop_token>`):
  https://developer.apple.com/documentation/xcode-release-notes/xcode-26-release-notes
- NDK C++ library support: https://developer.android.com/ndk/guides/cpp-support
- bionic `getrandom` (API 28): https://android.googlesource.com/platform/bionic/+/master/libc/include/sys/random.h
- `CCRandomGenerateBytes`: https://blog.xoria.org/randomness-on-apple-platforms/
- `BCryptGenRandom`: https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptgenrandom
- MSVC STL hardening: https://github.com/microsoft/STL/wiki/STL-Hardening
- `-mguard=cf` for MinGW: https://reviews.llvm.org/D132810
- Catch2 and `CROSSCOMPILING_EMULATOR`: https://github.com/catchorg/Catch2/blob/devel/docs/cmake-integration.md
- llvm-mingw: https://github.com/mstorsjo/llvm-mingw
- manylinux: https://github.com/pypa/manylinux
