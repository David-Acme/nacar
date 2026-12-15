# Android

Targets: `android-x86_64-debug`, `android-x86_64-release` and `android-arm64-release`, built with NDK r30 (LLVM 21) for API 29 and libc++ linked statically (`c++_static`). The tests run through `cmake/nacar-run-android.cmake`, which is `CMAKE_CROSSCOMPILING_EMULATOR` for the `android-*` presets.

## Requirements

- `adb` with shell protocol v2 (verified with adb 1.0.41 against an API 35 x86_64 emulator).
- `NACAR_ANDROID_SERIAL` names the device (`adb -s`). `NACAR_ANDROID_RUN_ID` names the staging directory `/data/local/tmp/nacar-<id>/`.

## What the runner does for each test

1. Creates `/data/local/tmp/nacar-<id>/<random 16 hex digits>/` on the device.
2. Pushes the program, every absolute-path argument that is an existing file, and every `lib*.so` found in the program's directory or in `NACAR_ANDROID_LIBRARY_DIRS`. Pushed files are named `<argument index>-<file name>`, so two files with the same name do not clash.
3. Runs the program with the device directory as working directory, `TMPDIR` and `LD_LIBRARY_PATH` set to it, and the arguments rewritten to device paths. The shell command ends with `; echo NACAR_RC_<nonce>=$?`, where the nonce is random for each run.
4. Pulls back every absolute-path argument that did not exist on the host before the run. Catch2 discovery uses this to read its `--out` listing.
5. Removes the device directory, also when staging failed.
6. Removes the marker line from captured stdout and prints the rest. Stderr is not captured: the program's stderr reaches the runner's stderr directly.
7. Exits with the program's code. If the marker is missing, the runner fails with exit code 1.

The runner accepts only a marker that carries this run's nonce at the end of the output, so text the program prints (such as a line that looks like a marker with another nonce) cannot change the exit code.

## Limits

- Directory arguments are not pushed. The tree gates and the format check in `tests/gates` read the source tree, so they register only for native builds; the host build runs them.
- A helper script (`cmake -P`) that runs a target binary must run it through the target's `CROSSCOMPILING_EMULATOR`, as `nacar-check-probe.cmake` and `nacar-hardening-check.cmake` do. libc++ in fast hardening mode traps without a message, so the bounds probe reports 132 (SIGILL) on x86_64 and 133 (SIGTRAP) on arm64 through this runner.
- `std::chrono::time_zone` does not exist in the NDK's libc++. `TimeZone` does not need it: it reads zones with nacar's TZif engine from the packed tzdata file (ADR 0005).
- Only the x86_64 emulator has been run. The arm64 preset is build-only here.

## Time zone name

- With `TZ` unset, the zone name is the `persist.sys.timezone` property. nacar reads it with `__system_property_find` and `__system_property_read_callback`. It no longer calls `__system_property_get`, which bionic marks deprecated. bionic's `sys/system_properties.h` says the read callback is "Available since API level 26" (https://android.googlesource.com/platform/bionic/+/refs/heads/main/libc/include/sys/system_properties.h). The floor is API 29, so no runtime check is needed.
- An absent or empty property means UTC, as before.
- Test: `nacar-test-base-time-tz-android` (unit, on the emulator) reads `ro.build.version.sdk`, an absent property, and the no-`TZ` zone.

## CI coverage

- `android-x86_64-debug` builds, and its tests run on an API 35 emulator (`android-emulator` job of `.github/workflows/platforms.yml`).
- `android-arm64-release` and `android-x86_64-release` are built in the `android-build` job, with no emulator and no tests. Their failing objects are compared with `.github/expected-failures/<preset>.txt`; both lists are empty, so every object must compile and every target must link. The build shows that the code compiles and links for arm64; it does not run anything on arm64, so no arm64 test runs in CI.
