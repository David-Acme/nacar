# 0042. Compiling .nac at build time: the host CLI for cross builds

Status: Proposed, 2026-12-17 (implementer; the owner accepts the record).

## Context

An app embeds its UI as a compiled blob. The `nacar` CLI compiles one `.nac` file to a deterministic blob: `nacar compile <source.nac> --out <file>` (`docs/reference/cli.md`). The build still lacked a step that runs it. This record covers that step, the first piece of the F1 hello-world slice (`examples/hello/nacar-hello`).

Native builds have no problem: the `nacar` target is built in the same tree and can run. Cross presets (`mingw-*`, `android-*`, `ios-*`) build `nacar` as a target binary, which cannot run on the build host. The blob compile needs a CLI that runs on the host, and the build needs to say where it is.

Three constraints shape the choice:

- Rule of ADR 0031: no quick route, and a missing input is not replaced by "whatever the system has". So the cross build must not search the system for a `nacar`.
- The top-level `CMakeLists.txt` already calls `nacar_find_conan_package` for ten libraries (`tl-expected`, `fmt`, `utf8proc`, `FastFloat`, `yoga`, `yyjson`, `harfbuzz`, `freetype`, `SheenBidi`, `libunibreak`), and for Catch2 when tests are on. A second CMake configure of the same tree for the host therefore needs a host Conan install of all of them.
- Existing tests configure and build nested projects through `cmake -P` scripts (`tests/cmake/embed-namespace-check.cmake`, `tests/cmake/tidy-configure-check.cmake`).

## Research

Mature projects solve "a tool that must run on the build host" in three ways.

1. **A variable that names a directory of host-built tools, required in cross builds.** Qt 6 needs `QT_HOST_PATH`, the install location of a host Qt, to find the tools that run on the host (`moc`, `rcc`, `androiddeployqt`). Its docs say "When cross-compiling, this variable must be set" ([Qt, QT_HOST_PATH](https://doc.qt.io/qt-6/cmake-variable-qt-host-path.html)). Qt 6 dropped building host tools inside every cross build, and its build-system post says Qt 5 had rebuilt them for each cross build ([Qt blog, Qt 6 build system](https://www.qt.io/blog/qt-6-build-system)). A missing variable stops configure: users report "You need to set QT_HOST_PATH to cross compile Qt" ([Qt forum](https://forum.qt.io/topic/130820/qt-6-2-0-you-need-to-set-qt_host_path-to-cross-compile-qt)).
2. **LLVM: a directory of host executables, or an automatic native sub-build.** `LLVM_NATIVE_TOOL_DIR` is "Full path to a directory containing executables for the build host", and when it holds the expected tools "no separate native versions of those executables will be built" ([LLVM, Building with CMake](https://llvm.org/docs/CMake.html)). Without it, `build_native_tool()` in `llvm/cmake/modules/CrossCompile.cmake` configures the same source tree a second time in `${PROJECT}_NATIVE_BUILD`, with the tests and examples turned off, and builds only the requested tool. It exposes the result as a file path, not a target ([CrossCompile.cmake](https://raw.githubusercontent.com/llvm/llvm-project/main/llvm/cmake/modules/CrossCompile.cmake)).
3. **CMake's own pattern: build the tool in a native build, export it, import it in the cross build.** The Mastering CMake chapter builds the tool only in the native build, exports it as an executable target to a script, and includes that script in the cross build, where it is an imported target. It also advises `CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER` so that host programs are searched on the host ([Mastering CMake, Cross Compiling](https://cmake.org/cmake/help/book/mastering-cmake/chapter/Cross%20Compiling%20With%20CMake.html)).

Protobuf follows the same idea for `protoc`: a cross build takes a host compiler through `Protobuf_PROTOC_EXECUTABLE`, and the module documents it as the path to `protoc` ([FindProtobuf](https://cmake.org/cmake/help/latest/module/FindProtobuf.html)).

## Measurements in this tree

Native debug tree (`build/debug`, ccache warm, `nacar-capped`, no `-j`):

| Step | Result |
|---|---|
| Configure of `debug` | 2 s, exit 0 (`build/scratch-logs/debug-configure.log`) |
| `cmake --build --target nacar` (the CLI and its libraries) | 18 s, 58 steps (`build/scratch-logs/debug-nacar.log`) |
| Cold: new tree, `CCACHE_DISABLE=1`, configure then `--target nacar` | configure 11 s; build 39 s, 58 steps (`build/scratch-logs/cold-configure.log`, `cold-nacar.log`) |
| `cmake --build --target nacar-test-nac-build` | 9 s, 9 steps |
| Configure of `mingw-x86_64-debug` without `NACAR_HOST_TOOLS_DIR` | exit 1 at the new check, 2.2 s |

The CLI build is the only host work a cross build would need. Option A adds a second configure and a second build inside every cross build directory, on top of the host Conan install it needs. That is 11 s and 39 s cold, for each cross build directory, before the Conan install.

## Decision

### Native builds

`nacar_compile_nac` runs the in-tree `nacar` target. Nothing is set and no extra step is needed. The build depends on the target, so a rebuilt CLI recompiles every blob.

### Cross builds

One cache variable names the directory: `NACAR_HOST_TOOLS_DIR`, the directory of a native `nacar` CLI. It is required whenever `nacar_compile_nac` runs in a cross build. `cmake/nacar-nac.cmake` checks it at configure time and stops with a message when:

- the variable is empty;
- `<dir>/nacar` (`nacar.exe` on a Windows host) does not exist;
- `nacar --version` does not exit 0 or does not print `nacar <PROJECT_VERSION>`. This catches a binary of another host and a stale project version.

The check runs only when the function is called. A cross build that compiles no `.nac` file does not need the variable. The check creates the imported executable `nacar-host-cli`, whose `IMPORTED_LOCATION` is the host CLI. The blob command and its `DEPENDS` use that target, so a rebuilt host CLI recompiles every blob. The test in `tests/nac-build` builds such a blob in each cross tree, so today every cross tree that builds tests needs the variable.

### Options not taken

- **A: automatic native sub-build (LLVM style).** It needs a host Conan install of all ten packages anyway, so the manual step stays. It adds a configure and a CLI build inside each cross tree, repeated for every cross directory: 2 s and 18 s warm in this tree, before the cold cost. Rejected.
- **C: CMake export and `find_package` (CMake book style).** It works, but it needs the native configure to write an export file and the cross configure to read it, which is more state than a directory holding one executable. The executable check `nacar --version` gives the same safety. Rejected for now; see Open.
- **Preset default of `NACAR_HOST_TOOLS_DIR`.** A preset that names `build/debug/tools/cli` would move the step into the preset without making the directory exist. Not taken: the variable stays explicit on the command line, and CI passes it.

### Blob naming and layout

- Outputs: `build/generated/nac/<NAME>/<stem>.nacb`, one blob per `.nac` file.
- The table: `nacar_embed_files` with the given `NAME` and `NAMESPACE`. Stems must be unique, so two sources named `a.nac` in different folders fail at configure time.
- The function rejects a source name outside `[A-Za-z0-9_][A-Za-z0-9_.-]*\.nac`, so the name is valid in a C++ string literal.

### Tests (`tests/nac-build`)

- `nacar-test-nac-build` (Catch2) embeds `sources/card.nac` through the function and a reference blob from a direct `nacar compile` of the same file. It checks that the two are byte-identical and that the embedded blob decodes and verifies with `vm::decodeBlob` and `vm::verifyProgram`. Under Wine in `mingw-x86_64-debug` it runs as a PE binary.
- `nac-build-invalid-source` (ctest) configures a native probe project in `tests/nac-build/invalid`. The project uses the function on `sources/invalid-missing-unit.nac`, and the test checks that the build fails and prints `[check.missing-unit]` and the file name. The probe is a separate project because `nacar_embed_files` registers each embed target globally, and with `NACAR_TIDY=ON` (the `clang-debug` preset) the `tidy` target depends on all of them. A failing blob in the main tree would break `tidy`.

### CI (`.github/workflows/platforms.yml`)

- Two new jobs build the native CLI once per host OS: `host-tools-linux` (the `debug` preset, Conan profile of `ci.yml`'s debug job, so the `gcc` cache key is shared) and `host-tools-macos` (the `macos-debug` preset with the `macos` profile, same cache key as the macOS job). Each job builds only the `nacar` target, copies it to `build/host-tools/nacar`, runs `nacar --version`, and saves the directory with `actions/cache` under `nacar-host-tools-<os>-<run_id>-<run_attempt>`.
- The cross jobs (`android-emulator`, `android-build`, `mingw-wine`, `ios-simulator`, `ios-device`) declare `needs:` on their host job, restore the same key with `fail-on-cache-miss: true`, run `chmod +x`, and pass `-DNACAR_HOST_TOOLS_DIR="$GITHUB_WORKSPACE/build/host-tools"` to their configure step.
- Why `actions/cache` and not an artifact: the repository pins `actions/upload-artifact` but no `actions/download-artifact`. A new action pin needs a commit SHA that could not be verified offline. `actions/cache` is already pinned. The key includes the run id and attempt, so a re-run never restores a stale binary.
- Cost, per run: one host Conan install and one CLI build per host OS, plus a restore in each cross job. The cross jobs wait for their host job, so its duration adds to their wall clock.

## Consequences

- A cross configure that builds tests needs `NACAR_HOST_TOOLS_DIR`, and so does every CI cross job. A developer builds `nacar` in a native tree once and then configures.
- The version check compares `nacar X.Y.Z` only. Two CLIs of the same version but different commits pass it. The target runtime still decodes and verifies the embedded blob, so a host CLI whose blob format the target runtime rejects fails the test for that fixture. The byte comparison alone would not catch it, because both blobs come from the same host CLI. A commit-level check would need the CLI to print a build identifier, which is a change in `tools/cli`.
- A rebuild of the native CLI rebuilds every cross blob. This is the intended link between the compiler and its output.
- `nacar_compile_nac` uses `nacar_embed_files`, so each call adds an embed target to the global list that `tidy` depends on. Every blob the project embeds must therefore compile. The invalid-source test avoids this by using a separate project.

## Open

- MSVC and iOS are not built here. MSVC uses the native `nacar` target, which `windows-msvc-*` builds in CI. The iOS jobs need the new `host-tools-macos` job to pass in CI, which was not run.
- Android emulator tests were not run here: the android configure and the test target build were run, and the emulator was not started.
- A commit identity for the host CLI (see Consequences). Option C (export file) can replace the directory variable if the team prefers a CMake package.
- The CI host job's Conan install and its cold cost on the runner are not measured; the timings above are local, and the cold row has no Conan install.

## Sources

- Qt, `QT_HOST_PATH`: https://doc.qt.io/qt-6/cmake-variable-qt-host-path.html
- Qt blog, Qt 6 build system: https://www.qt.io/blog/qt-6-build-system
- Qt forum, "You need to set QT_HOST_PATH to cross compile Qt": https://forum.qt.io/topic/130820/qt-6-2-0-you-need-to-set-qt_host_path-to-cross-compile-qt
- LLVM, Building LLVM with CMake (`LLVM_NATIVE_TOOL_DIR`): https://llvm.org/docs/CMake.html
- LLVM, `llvm/cmake/modules/CrossCompile.cmake` (`build_native_tool`): https://raw.githubusercontent.com/llvm/llvm-project/main/llvm/cmake/modules/CrossCompile.cmake
- Mastering CMake, Cross Compiling With CMake: https://cmake.org/cmake/help/book/mastering-cmake/chapter/Cross%20Compiling%20With%20CMake.html
- CMake, FindProtobuf (`Protobuf_PROTOC_EXECUTABLE`): https://cmake.org/cmake/help/latest/module/FindProtobuf.html
- ADR 0031, the recommended solution: `docs/decisions/0031-recommended-solution-not-the-quick-route.md`
- Repository: `cmake/nacar-embed.cmake`, `tests/cmake/embed-namespace-check.cmake`, `docs/reference/cli.md`, `docs/reference/platforms/nac-compile.md`
