# macOS and iOS

The presets `macos-debug`, `macos-release`, `ios-simulator-debug` and `ios-arm64-release` need a Mac with Xcode 26 or later (`docs/decisions/0004-platform-support.md`). The Conan profiles `macos`, `ios-simulator` and `ios-arm64` set the deployment targets to macOS 13.3 and iOS 16.0.

That decision record is inconsistent on the iOS floor: its table says iOS 16, but its note says floating-point formatting in Apple's libc++ needs iOS 16.3. The profiles follow the table. Until the owner settles which value is right, `ios-simulator-debug` and `ios-arm64-release` may build against a too-low deployment target.

The iOS simulator runner calls `xcrun simctl spawn <device> <program> <arguments>`. The device defaults to `booted`; set `NACAR_IOS_SIMULATOR` to pick another. The simulator uses the host file system, so the runner does not copy the program or its arguments. The runner forwards the exit status that `simctl spawn` reports; that status has not been checked on a Mac yet.

These presets were written on a Linux machine and have not been built or run there. The repository has no CI workflow yet (`.github` does not exist), so nothing runs them automatically.
