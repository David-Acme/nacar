# Compiling `.nac` sources at build time

`nacar_compile_nac` runs the `nacar` CLI on `.nac` files during the build and embeds each blob in a target. It is defined in `cmake/nacar-nac.cmake` and embeds through `nacar_embed_files`. ADR 0042 records the design.

## Arguments

```cmake
nacar_compile_nac(TARGET <target> NAME <identifier> NAMESPACE <namespace> SOURCES <file.nac>...)
```

| Argument | Meaning |
|---|---|
| `TARGET` | The target that receives the embedded table. |
| `NAME` | A C++ identifier. It names the table function, the generated `<NAME>.hxx` and `<NAME>.cc`, and the directory `build/generated/nac/<NAME>`. |
| `NAMESPACE` | A qualified C++ name for the table, such as `nacar::app::hello`. |
| `SOURCES` | `.nac` files, relative to the calling directory or absolute. A name uses letters, digits, `_`, `-` or `.`. Two sources with the same stem are an error. |

Each `<stem>.nac` becomes `<stem>.nacb` in `build/generated/nac/<NAME>/`. The table has one entry per blob, named `<stem>.nacb`. Its function returns `std::span<const nacar::embed::EmbeddedFile>`, and each entry has `name` and `bytes`.

## Build behaviour

- A diagnostic from the compiler fails the build and prints the CLI's line, for example `src/Card.nac:2:12: Number has no unit; only a bare 0 may omit it [check.missing-unit]`.
- Changing a `.nac` file recompiles its blob and relinks the target.
- Rebuilding the `nacar` CLI recompiles every blob, because the CLI is a dependency of each compile.
- In a cross build, changing a source under `src/`, `include/`, `tools/cli/` or `conan/`, or `conanfile.py`, re-checks the host CLI and then recompiles the blobs.
- An unchanged rebuild does no work.

## The host CLI

A blob is compiled by a `nacar` CLI that runs on the build host.

- Native build (Linux, macOS, MSVC): the `nacar` target of the same tree. Nothing to set.
- Cross build (`CMAKE_CROSSCOMPILING`, such as `mingw-*`, `android-*` and `ios-*`): set `NACAR_HOST_TOOLS_DIR` to a directory that holds the `nacar` CLI of this source tree, built for the build host. The usual value is the `tools/cli` directory of a native build:

```sh
cmake --preset debug
cmake --build --preset debug --target nacar
cmake --preset mingw-x86_64-debug -DNACAR_HOST_TOOLS_DIR="$PWD/build/debug/tools/cli"
```

Configure stops with an error in three cases: the variable is empty, the directory has no `nacar` executable, or `nacar --version` does not print `nacar <version>` of this project. The last case catches a binary built for another host, such as a Windows `.exe` on Linux.

A version check alone cannot tell a stale CLI from a current one, so the build checks more. In a cross build, every `.nac` blob waits for a stamp that compares the host CLI with this source tree: `nacar --fingerprint` prints a SHA-256 over the source files the compiler is built from, and the stamp fails when the two values differ. The message names both values and the fix. A CLI built before this check, which prints no fingerprint, fails the same way.

The fingerprint covers `src/`, `include/`, `tools/cli/` and `conan/`, plus `conanfile.py`. It does not cover CMake files or the flags the host CLI was built with, so build the host CLI from the same commit with the same preset as the target.

## Example

```cmake
add_library(hello STATIC main.cc)
nacar_compile_nac(TARGET hello NAME helloScreens NAMESPACE nacar::app::hello SOURCES src/Home.nac src/Settings.nac)
```

Then `main.cc` can `#include "helloScreens.hxx"` and read the table with `nacar::app::hello::helloScreens()`.
