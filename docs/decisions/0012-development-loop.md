# 0012. Development loop: relaunch for C++, live reload for .nac

Status: Accepted, 2026-12-15 (owner). Result of spike S6 for the development loop. Windows and macOS notification latency and a quiet-machine rerun stay open. Measurements and commands: `docs/spikes/s6-devloop.md`.

## Context

The proposal sets two budgets for the development loop (section 22): a `.nac` edit visible within 200 ms, and a C++ edit followed by a relaunch within 5 s. The spike asked whether nacar meets them on desktop, with which build setup and which runtime architecture.

Measured on Linux (AMD Ryzen 7 5825U, 16 threads, gcc 16.2.1, clang 23.1.5, shared machine at load 15 to 23; medians of 5 runs):

- A one-line edit in a `.cc` file rebuilds and relaunches the test binary in 2.8 to 3.8 s across the variants that build. A one-line edit in a test file takes 2.4 to 4.8 s in every variant except the baseline, which takes 5.9 s.
- A one-line edit in `include/nacar/base/error/result.hxx` recompiles 6 TUs of one test binary and takes 7.0 to 13.4 s in every variant. Under `-ftime-trace`, `<format>` and `<chrono>` are the largest header costs in the base layer: `log.hxx` reaches them through `clock.hxx` and `instant.hxx`.
- Precompiled headers for the test targets gave the largest gain (header edit 12.6 s to 7.0 s; test edit 5.9 s to 2.4 s). mold and lld helped slightly. Unity does not compile the test targets, and split DWARF did not help.
- File notification with inotify takes 17 µs (in-place save) and 153 µs (atomic rename save) at the median. A 100 KB message takes 13 µs through shared memory and 51 µs through a Unix socket. The 200 ms budget is therefore spent on parse, compile and the first frame.

Prior art: Flutter hot reload keeps state and does not rerun `main()`. Live++ and Unreal Live Coding patch the running process and document limits on layout changes, constructor defaults and shutdown. dlopen keeps a library loaded until its refcount reaches zero, and statics are not reinitialised on reload. Apple guideline 2.5.2 forbids downloaded code that changes an app's features, and Android 10 restricts executing files from app storage and modifying loaded library code in memory.

## Decision

- C++ edits relaunch the app. The app keeps its state through a snapshot and restores it on start. Reloading user C++ in process (dlopen) is not adopted; it is revisited only with a stable C ABI and a state migration design.
- `.nac` edits reload the bytecode in process with the state kept. The process watches the source file (inotify on Linux; FSEvents and ReadDirectoryChangesW are to be measured). Parse and compile cost belongs to S3.
- Linux development builds use mold or lld for linking and precompiled headers for the test targets (standard headers and Catch2). Split DWARF is off by default.
- Unity builds are not enabled for the test targets, and not for the library targets either.
- Header hygiene is a condition of the C++ budget: no `<chrono>` or `<format>` in public headers that most TUs reach, and `log.hxx` includes `fmt/base.h` if it needs only the fmt core (to be measured). Whether `Instant` may expose `std::chrono` in its public header is an owner decision, not settled here.

## Consequences

- `.cc` and test-file edits meet the 5 s budget. Edits to widely included base-layer headers do not, until the header rules land. A full base-layer edit was not measured.
- Every app state type must be serializable for relaunch. This cost is paid once per state type.
- `.nac` reload depends on a contract between the `.nac` files and the C++ signatures they call. A signature change regenerates the contract, and that change is a C++ edit, which relaunches the app.
- If unity is ever enabled for tests, test files must stop sharing helper names in anonymous namespaces. The `base-money` tests collide today.
- Windows and macOS notification behaviour is unmeasured. The file watcher design is not accepted for those platforms until it is measured there.
- The dev loop does not change what may ship: code loading on iOS and Android stays within the platform rules above.

## Sources

- Proposal, sections 6, 9.2, 20, 21, 22 and 26: `research_notes/Framework UI propio/propuesta-nacar-v2-cpp.md`
- Spike document: `docs/spikes/s6-devloop.md`
- Flutter hot reload: https://docs.flutter.dev/tools/hot-reload
- Live++ documentation: https://liveplusplus.tech/docs/documentation.html
- Unreal Engine Live Coding: https://dev.epicgames.com/documentation/en-us/unreal-engine/using-live-coding-to-recompile-unreal-engine-applications-at-runtime
- dlopen(3): https://man7.org/linux/man-pages/man3/dlopen.3.html
- inotify(7): https://man7.org/linux/man-pages/man7/inotify.7.html
- ReadDirectoryChangesW: https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw
- FSEvents latency parameter (mirrored macOS 10.8 SDK header): https://jenkins.heirloomcomputing.com/downloads/MacOSX10.8.sdk/System/Library/Frameworks/CoreServices.framework/Frameworks/CarbonCore.framework/Headers/FSEvents.h
- Apple App Review Guideline 2.5.2: https://developer.apple.com/app-store/review/guidelines/
- Android 10 behavior changes: https://developer.android.com/about/versions/10/behavior-changes-10
- ccache manual: https://ccache.dev/manual/latest.html
