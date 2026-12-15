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

- Directory arguments are not pushed. A test that gives the program a host directory (the tree gates in `tests/gates`) cannot read it on the device.
- Tests that execute a target binary through a helper script (`cmake -P` with `$<TARGET_FILE:...>`) bypass the runner and run on the host. `hardening-bounds` and the gate check scripts are of this kind.
- Only the x86_64 emulator has been run. The arm64 preset is build-only here.
