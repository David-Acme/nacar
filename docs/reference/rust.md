# Rust binding

`bindings/rust/` is a Cargo workspace with two members. The first is `nacar-sys`, the raw FFI crate over `include/nacar/nacar.h`. The second is `nacar-hello`, the hello world from spec 6.4, in `bindings/rust/examples/hello`. The workspace has no safe wrapper yet (see "Not decided").

`nacar-sys` depends on nothing, and its build needs no libclang, no bindgen and no network. Its declarations are generated once and committed as `nacar-sys/src/bindings.rs`.

## Linking nacar_capi

`nacar-sys/build.rs` reads `NACAR_LIB_DIR`, the directory that holds the `nacar_capi` link library, and emits `-l nacar`. The build fails when the file for the target is missing:

| Target | File in `NACAR_LIB_DIR` | Built by CMake as |
|---|---|---|
| Linux, Android | `libnacar.so` | `build/<preset>/src/capi/libnacar.so` |
| macOS | `libnacar.dylib` | `build/<preset>/src/capi/libnacar.dylib` |
| Windows, MSVC | `nacar.lib` | the import library, in CMake's archive directory (not built on Windows in this change; see the CI notes) |

On Windows the DLL, `nacar.dll`, is in `build/<preset>/bin` because CMake puts runtime outputs there. The run-time loader must find the shared library. `build.rs` does not set an rpath, because a build script's rpath does not reach a binary of another package, so the environment does it:

| Platform | Variable |
|---|---|
| Linux | `LD_LIBRARY_PATH` set to the `NACAR_LIB_DIR` directory |
| macOS | `DYLD_LIBRARY_PATH` set to the `NACAR_LIB_DIR` directory |
| Windows | `PATH` with `build\<preset>\bin` added |

## Build and run

From the repository root, on Linux:

```sh
cmake --preset release
cmake --build --preset release --target nacar_capi
export NACAR_LIB_DIR="$PWD/build/release/src/capi"
export LD_LIBRARY_PATH="$NACAR_LIB_DIR"
cargo test --locked --manifest-path bindings/rust/Cargo.toml
cargo run --locked --manifest-path bindings/rust/Cargo.toml -p nacar-hello
```

The hello world calls `nacar_version_get`, creates and destroys an app, reads its id back, and checks two failures. An invalid id must give `abi.invalid-app-id` with its message, and a null output pointer must give `abi.null-argument`. `cargo test` runs the same checks.

The Rust toolchain is 1.100.1 in CI. The manifest sets `rust-version = "1.85"`, the first stable release with edition 2024.

## Regenerating bindings.rs

`bindings.rs` is generated with bindgen-cli 0.73.2, the version that `cmake/nacar-check-rust-drift.cmake` pins. Install that version under the build directory and regenerate:

```sh
cargo install --locked --root build/bindgen bindgen-cli --version 0.73.2
cmake -DBINDGEN="$PWD/build/bindgen/bin/bindgen" -DROOT="$PWD" \
  -DWORK="$PWD/build/bindgen/work" -DREGENERATE=ON \
  -P cmake/nacar-check-rust-drift.cmake
```

The bindgen options live only in `cmake/nacar-check-rust-drift.cmake`, so the regeneration command and the drift check cannot disagree. Do not edit `bindings.rs` by hand. The options are:

- `--allowlist-function "nacar_.*"` and `--allowlist-type "nacar_.*"`: only the C ABI is generated. Other names in the header, such as `NACAR_API`, are not.
- `--no-layout-tests`: the generated tests assert the layout of the host that runs bindgen. The C ABI is defined by the header and by `abi/nacar.abi`, not by that host.
- `--use-core`: the output names `core::ffi` types, so it does not need `std`.
- `--rust-edition 2024` and `--rust-target 1.85`: the generated code uses `unsafe extern` blocks, which need the 2024 edition.
- `--disable-header-comment`: no generated comment. The repository has no comments in code.
- `--formatter prettyplease`: the formatter compiled into bindgen-cli 0.73.2. Without it bindgen pipes its output through whatever `rustfmt` is on the PATH, so the result depends on that rustfmt's version, and on Windows rustfmt falls back to CRLF line endings, which made the drift check fail on the windows-11-arm runners.

The output was the same with two libclang versions: the one from LLVM 23.1.5, which generated the committed file, and LLVM 18 (the libclang 18.1.1 wheel). CI uses the LLVM 18 that Ubuntu 24.04 packages, so a different libclang that changes the output would show up as a drift failure. The zstd-sys crate 2.2.0 uses the same pattern: committed `src/bindings_*.rs`, regenerated only behind an opt-in `bindgen` feature, with `layout_tests(false)`, `use_core()` and `rust_target`.

## Checks

The ctests that guard the binding are in `tests/rust/CMakeLists.txt`.

- `rust-symbols` (`cmake/nacar-check-rust-surface.cmake`): every name in `abi/nacar.symbols` has a `pub fn` in `bindings.rs`, and the `EXPECTED_VERSION` constant of the hello world equals the CMake project version. It needs no bindgen.
- `rust-bindings-drift` (`cmake/nacar-check-rust-drift.cmake`): regenerates the bindings with the pinned bindgen-cli and fails unless the committed file is byte-identical. It finds `bindgen` on `PATH`, or the path in `-DNACAR_BINDGEN`. Without it the test is reported as `Skipped` with the reason `nacar-skip:`.
- `rust-build`, `rust-test` and `rust-hello` build `nacar-hello` against the `nacar_capi` that CMake built, run `cargo test --locked`, and run the hello world. They are registered only when `cargo` is on the path and the build is not a cross build. `rust-test` is not registered under `asan` or `tsan`, because cargo would run the instrumented library without the sanitizer runtime. Under those two presets the hello world runs with the runtime preloaded.

The hello world takes its expected version from `EXPECTED_VERSION`. The C header has no version macros: CMake passes `NACAR_VERSION_*` as compile definitions to `nacar_capi`. So the version is pinned in the Rust crate and checked against `project()` by `rust-symbols`.

## Continuous integration

`.github/workflows/rust.yml` has three jobs. Each one builds `nacar_capi` with its release preset and runs `cargo test --locked` and the hello world.

- `linux`: the `ubuntu:24.04` container of the main Linux job, Rust 1.100.1, `libclang-dev`. It installs the pinned bindgen-cli into a cache directory before configuring, then runs `ctest -R "^rust-"`, which includes the drift check.
- `windows`: `windows-2025` with the MSVC release preset and the Visual Studio developer environment.
- `macos`: `macos-15`, arm64, Apple clang.

## Sizes

Measured on Linux x86_64 with the release preset (GCC 16.2.1, `-O2`) and `cargo build --release` (rustc 1.99.1, the local toolchain, not 1.100.1):

| Artifact | Bytes |
|---|---|
| `nacar-hello`, stripped (`strip`) | 346,424 |
| `nacar-hello`, not stripped | 456,184 |
| `libnacar.so`, stripped | 14,232 |
| `libnacar.so`, not stripped | 16,056 |

The hello binary is dynamically linked to `libnacar.so`, so its size is the Rust runtime and the bindings. The budget of spec 22 is 4 MB for the hello world of the core without plugins, and the stripped binary is well under it.

## Dependencies and licences

`nacar-sys` and `nacar-hello` have no registry dependencies. `bindings/rust/Cargo.lock` lists only the two workspace members. The licences gate reads that file. A registry crate in it needs a record in `licenses/third-party.txt` with its exact name and version, and its licence in the allowlist; the gate fails until then.

bindgen-cli is a host build tool, not code the product links, so it has no record (see the licences gate reference).

## Not decided

- The safe wrapper crate. Spec 6.4 says it may be written later or in 1.x.
- Publishing to crates.io. Both crates set `publish = false`.
- Static linking. Only the dynamic `nacar_capi` is linked.
