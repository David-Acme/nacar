# Contributing to nacar

This file says how to build nacar, what a change needs and how to send it.
The rules for the code are in [RULES.md](../RULES.md). Read them before you write code.

## Build

Install Conan 2, CMake 3.28 or later, Ninja and ccache. Install the dependencies once:

```sh
conan install . --output-folder=build/conan-debug --build=missing -s build_type=Debug -s compiler.cppstd=20
conan install . --output-folder=build/conan-release --build=missing -s build_type=Release -s compiler.cppstd=20
```

Configure, build and test with a preset:

```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

The Linux presets are `debug`, `clang-debug`, `asan`, `tsan`, `coverage`, `fuzz`, `release` and `clang-release`. Build and test the presets that your change can affect. The other platforms have their own presets in [CMakePresets.json](../CMakePresets.json).

## Gates and clang-tidy

A change must pass the gates and the lint checks that CI runs (see `.github/workflows/ci.yml`):

- `nacar-gate comments`, `nacar-gate banned`, `nacar-gate layout` and `nacar-gate log-content` on the repository. The log content gate is described in [the log content gate reference](reference/gates/log-content.md).
- The clang-format check: `cmake -DCLANG_FORMAT="$(command -v clang-format)" -DROOT="$PWD" -P cmake/nacar-check-format.cmake`.
- clang-tidy: `cmake --preset clang-debug && cmake --build --preset clang-debug --target tidy`.
- The fuzz targets, when a change touches a parser: `cmake --preset fuzz && cmake --build --preset fuzz --target nacar-fuzz && ctest --preset fuzz -L fuzz`. CI runs them for 60 seconds each on every pull request and for an hour each every night; see [fuzzing.md](reference/fuzzing.md).

## Tests

Every change ships with the tests that cover it. See the Tests section of [RULES.md](../RULES.md).

### Time zone of a test run

`NACAR_TEST_TZ` sets the `TZ` variable of every registered test. Leave it empty to inherit the zone of the shell, give a zone name such as `Pacific/Kiritimati`, or give `random`. With `random`, configure picks one zone from the list in [cmake/nacar-test-tz.cmake](../cmake/nacar-test-tz.cmake) and prints it with its seed:

```
-- Test time zone: Pacific/Kiritimati (NACAR_TEST_TZ=random, NACAR_TEST_TZ_SEED=20261215101112)
```

To replay a run, configure with the same seed and the same preset, then build and test:

```sh
cmake --preset debug -DNACAR_TEST_TZ=random -DNACAR_TEST_TZ_SEED=20261215101112
cmake --build --preset debug
ctest --preset debug
```

The seed is kept in the build directory, so a later configure keeps the zone. To pick a new zone, clear the seed with `-DNACAR_TEST_TZ_SEED=`. Build again after a configure that changes the zone: Catch2 writes the unit tests' properties when each test executable is linked. A test that sets `TZ` itself, such as the probes in [tests/probes/CMakeLists.txt](../tests/probes/CMakeLists.txt), keeps its own value.

## Commits and pull requests

Commit messages and pull request titles follow [Conventional Commits 1.0.0](https://www.conventionalcommits.org/en/v1.0.0/):

```
type(scope): summary

Body that explains why the change is needed.
```

- The types are `feat`, `fix`, `perf`, `refactor`, `test`, `docs`, `build`, `ci`, `chore`, `revert`, `style` and `merge`.
- `merge` is for the maintainer's merge commits. Write them as `merge: <what>`.
- The scope is optional and lower case, for example `fix(time): ...`; separate several scopes with commas, as in `test(id,log): ...`.
- A `!` after the type or scope marks a breaking change.
- The body explains why the change is needed.

The `commit messages follow Conventional Commits` check in `.github/workflows/commits.yml` rejects a pull request whose title or commit subjects do not match. GitHub's own `Merge branch` and `Merge pull request` subjects are allowed.

A pull request to `main` needs its required checks to pass before the maintainer merges it. The checklist in the pull request template lists what to confirm.

Report security problems as described in [SECURITY.md](SECURITY.md), not in issues or pull requests.
