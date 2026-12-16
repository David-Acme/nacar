# macOS and iOS

The presets `macos-debug`, `macos-release`, `ios-simulator-debug` and `ios-arm64-release` need a Mac with Xcode 26 or later (`docs/decisions/0004-platform-support.md`). The Conan profiles `macos`, `ios-simulator` and `ios-arm64` set the deployment targets to macOS 13.3 and iOS 16.3, the floors in that record.

The iOS simulator runner calls `xcrun simctl spawn <device> <program> <arguments>`. The device defaults to `booted`; set `NACAR_IOS_SIMULATOR` to pick another. The simulator uses the host file system, so the runner does not copy the program or its arguments. `simctl spawn` passes the program only the variables named `SIMCTL_CHILD_<NAME>`, as `<NAME>`, so the runner sends `TZ` that way; an empty `TZ` arrives empty and an unset one stays unset. The runner forwards the exit status that `simctl spawn` reports. The `probe-check-*` tests check it in the simulator job of `.github/workflows/platforms.yml`: a normal exit arrives as 0, `exit(1)` as 1 and `std::abort` as 134.

These presets were written on a Linux machine and have not been built or run there. `.github/workflows/platforms.yml` runs them on GitHub's macOS runners.

The macOS presets run on two hosts:

- `macos-15` (arm64, Conan profile `macos`, `arch=armv8`), which selects the newest Xcode 26.
- `macos-15-intel` (x86_64, Conan profile `macos-x86_64`, `arch=x86_64`), which keeps the same deployment target of 13.3. The runner's image readme lists Xcode 26.0.1, 26.1.1, 26.2 and 26.3, so the job selects Xcode 26.3.

Both hosts build and run the tests of `macos-debug` and `macos-release`. The iOS device build is compiled but not run on a device. The Intel jobs are proven only in CI.

`.github/workflows/apple-probe.yml` runs a bash script on any of the free hosted Macs (`macos-15`, `macos-26`, `macos-15-intel`, `macos-26-intel`) when a user with write access dispatches it, for example:

```sh
gh workflow run apple-probe.yml --ref <branch> -f runner=macos-15 -f script='xcrun simctl list devices available'
```

The script starts in the repository root with Xcode 26 selected and Conan 2.30.0 on the path. Files written to `$PROBE_OUT` are uploaded with the output. With `-f tmate=true` the job also opens an SSH session for the dispatching user only, and stays up until that user exits it. The arm64 runners expose a Metal device that SDL_GPU accepts; `macos-15-intel` and the iOS simulator do not, so GPU tests run only on arm64 (measurements in ADR 0032). `docs/decisions/0032-apple-testing-without-a-mac.md` records why Apple testing uses these runners and never a macOS virtual machine on other hardware.
