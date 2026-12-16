# nacar

[![ci](https://github.com/David-Acme/nacar/actions/workflows/ci.yml/badge.svg)](https://github.com/David-Acme/nacar/actions/workflows/ci.yml) [![platforms](https://github.com/David-Acme/nacar/actions/workflows/platforms.yml/badge.svg)](https://github.com/David-Acme/nacar/actions/workflows/platforms.yml) [![OpenSSF Scorecard](https://api.scorecard.dev/projects/github.com/David-Acme/nacar/badge)](https://scorecard.dev/viewer/?uri=github.com/David-Acme/nacar)

nacar is an MIT-licensed declarative UI framework in strict C++20, in the spirit of Qt Quick and QML.
Screens are described in `.nac` files; the public interface is a C ABI with a header-only C++ wrapper.
This repository holds the `nacar::base` foundation (errors, time, test doubles) and the build system.

Rules are in [RULES.md](RULES.md), vocabulary in [CONTEXT.md](CONTEXT.md), and decisions in [docs/decisions](docs/decisions).

## Requirements

- CMake 3.28 or later, Ninja, ccache
- GCC 16 or Clang 23 (with clang-tidy and clang-format for the gates). Measured at
  commit 164bccb: the full suite passes with GCC 16.2 and Clang 23.1 (libstdc++ 16);
  GCC 13 to 15 and Clang 18 to 21 build but fail some tests, mainly time zones. See
  [docs/reference/platforms/linux.md](docs/reference/platforms/linux.md).
- Conan 2

## Install dependencies

Register the local recipes index once (see [CONTRIBUTING](docs/CONTRIBUTING.md#build)),
then run both commands. They write `build/conan-debug` and `build/conan-release`,
which the presets read.

```sh
conan remote add --force nacar-recipes ./conan/recipes --type=local-recipes-index
conan install . --output-folder=build/conan-debug --build=missing -s build_type=Debug -s compiler.cppstd=20
conan install . --output-folder=build/conan-release --build=missing -s build_type=Release -s compiler.cppstd=20
```

The dependencies are declared in `conanfile.py`. On Linux it also builds SDL3 3.4.16
with video support only, so no display-server packages are needed. Real Linux
windows need X11 or Wayland support, which is not enabled yet; see
[docs/reference/platform/desktop.md](docs/reference/platform/desktop.md).

## Configure, build and test

Each preset configures, builds and tests in its own directory under `build/`.

```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

| Preset | Compiler | Build | Purpose |
|---|---|---|---|
| `debug` | GCC | Debug | Day-to-day development |
| `clang-debug` | Clang | Debug | Second compiler gate |
| `asan` | Clang | Debug, ASan and UBSan | Memory and undefined behaviour |
| `tsan` | Clang | Debug, TSan | Data races |
| `coverage` | Clang | Debug, source-based coverage | Coverage reports |
| `release` | GCC | Release | Optimised build |

Run the same three commands with any preset name. Warnings are errors unless
`-DNACAR_WERROR=OFF` is passed. `NACAR_BUILD_TESTS`, `NACAR_SANITIZE`
(`address` or `thread`), `NACAR_COVERAGE`, `NACAR_FUZZ` and `NACAR_FUZZ_SECONDS`
(seconds per fuzz target, default 60; see [docs/reference/fuzzing.md](docs/reference/fuzzing.md))
are the other CMake options.

## Format and lint

```sh
clang-format --dry-run -Werror $(git ls-files '*.hxx' '*.cc')
clang-tidy -p build/clang-debug --quiet --header-filter='.*/(include|src)/.*' src/base/time/instant.cc
```

## License

MIT. See [LICENSE](LICENSE).
