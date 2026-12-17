# Building for other platforms

Each target platform has one configure preset, one build preset and, where a runner exists, one test preset. The preset names are the same in all three, and the build directory is `build/<preset>`.

| Preset | Host | Tests run |
|---|---|---|
| `android-x86_64-debug` | any | Android emulator or device (runner `cmake/nacar-run-android.cmake`) |
| `android-x86_64-release` | any | Android emulator or device (runner `cmake/nacar-run-android.cmake`); CI builds it only |
| `android-arm64-release` | any | build only: needs an arm64 device, and the x86_64 emulator cannot run it |
| `mingw-x86_64-debug`, `mingw-x86_64-release` | Linux | Wine (runner `cmake/nacar-run-wine.cmake`) |
| `windows-msvc-debug`, `windows-msvc-release` | Windows, x64 or arm64 | native |
| `windows-clang-cl-debug` | Windows | native |
| `macos-debug`, `macos-release` | macOS, arm64 or x86_64 | native |
| `ios-simulator-debug` | macOS | iOS simulator (runner `cmake/nacar-run-ios-simulator.cmake`) |
| `ios-arm64-release` | macOS | build only: a device is needed to run it |

The `mingw-*`, `windows-*`, `macos-*` and `ios-*` presets carry a `condition` on the host system, so `cmake --list-presets` shows only the ones the host can run.

## Dependencies with Conan

Each preset reads `build/conan-<preset>/conan_toolchain.cmake`. Create it once with the profile for its platform family (`conan/profiles/`) and the build type:

```sh
conan install . -pr:h=conan/profiles/android-x86_64 -pr:b=default -s build_type=Debug \
  --output-folder=build/conan-android-x86_64-debug --build=missing
```

The families are `android-x86_64`, `android-arm64`, `mingw-x86_64`, `windows-msvc`, `windows-msvc-arm64`, `windows-clang-cl`, `macos`, `macos-x86_64`, `ios-simulator` and `ios-arm64`. The `windows-msvc-arm64` and `macos-x86_64` profiles include `windows-msvc` and `macos` and change only `arch`. Use `-s build_type=Release` for the release presets, and give `--output-folder` the name `build/conan-<preset>`. The build profile `-pr:b=default` is the Linux host profile.

The profiles set `tools.cmake.cmaketoolchain:user_presets` to empty, so Conan does not write a `CMakeUserPresets.json` into the source tree.

## Host tools for cross builds

A cross build cannot run its own `nacar` CLI on the build host. Compiling `.nac` sources therefore needs `NACAR_HOST_TOOLS_DIR`, the directory of a native `nacar` CLI. Configure fails with a message when it is missing. The build then checks that the host CLI was built from this source tree, with `nacar --fingerprint`. Build the native `nacar` target first and give the cross configure its `tools/cli` directory. See [nac-compile.md](nac-compile.md).

## Environment

| Variable | Used by | Default |
|---|---|---|
| `NACAR_ANDROID_NDK` | `android-*` profiles | `~/Android/Sdk/ndk/30.0.16248370` (NDK r30 or later, libc++ 21; see `docs/decisions/0004-platform-support.md`) |
| `NACAR_LLVM_MINGW` | `mingw-x86_64` profile | `~/.local/share/nacar-toolchains/llvm-mingw-20261202-ucrt-ubuntu-22.04-x86_64` |
| `NACAR_WINE` | Wine runner | `~/.local/share/nacar-toolchains/wine-11.23-amd64-wow64/bin/wine` |
| `WINEPREFIX` | Wine runner | `~/.local/share/nacar-toolchains/wineprefix` |
| `NACAR_ANDROID_SERIAL` | Android runner | none: required (for example `emulator-5554`) |
| `NACAR_ANDROID_RUN_ID` | Android runner | none: required; letters, digits, `.`, `-` and `_` only |
| `NACAR_ANDROID_LIBRARY_DIRS` | Android runner | set by the `android-*` test presets to `build/<preset>/src/capi` |
| `NACAR_WINE_LIBRARY_DIRS` | Wine runner | set by the `mingw-*` test presets to `build/<preset>/src/capi` |
| `NACAR_IOS_SIMULATOR` | iOS runner | `booted` |

The Wine runner always runs Wine with `WINEDEBUG=-all` and without `DISPLAY` or `WAYLAND_DISPLAY`, so no crash dialog appears on the desktop.

## Running the tests

```sh
cmake --preset android-x86_64-debug
cmake --build --preset android-x86_64-debug -j 4
NACAR_ANDROID_SERIAL=emulator-5554 NACAR_ANDROID_RUN_ID=ci ctest --preset android-x86_64-debug -j 1
```

Run the Android tests with `-j 1`: the emulator handles one `adb` session at a time, and each test is a separate process that the runner pushes again.

Catch2 discovery runs when CTest starts, not at build time, because the `CMAKE_CATCH_DISCOVER_TESTS_DISCOVERY_MODE` cache variable is `PRE_TEST` in the cross presets. Discovery must run on the target, so it goes through the runner as well.

## Emulator runner contract

The runner receives the program and its arguments after `--`, as CMake passes them to `CMAKE_CROSSCOMPILING_EMULATOR`. Each runner ends with `cmake_language(EXIT <code>)` and returns the program's exit code. When the runner itself cannot run the program, it fails with exit code 1. A program killed by a signal on the device reports 128 plus the signal number, because the device shell reports it that way.
