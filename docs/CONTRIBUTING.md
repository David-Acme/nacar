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

- `nacar-gate comments`, `nacar-gate banned`, `nacar-gate layout`, `nacar-gate log-content` and `nacar-gate licenses` on the repository. The log content gate is described in [the log content gate reference](reference/gates/log-content.md), and the licenses gate in [the licenses gate reference](reference/gates/licenses.md). A new dependency needs its record in `licenses/third-party.txt` before it merges.
- The clang-format check: `cmake -DCLANG_FORMAT="$(command -v clang-format)" -DROOT="$PWD" -P cmake/nacar-check-format.cmake`.
- clang-tidy: `cmake --preset clang-debug && cmake --build --preset clang-debug --target tidy`.
- The fuzz targets, when a change touches a parser: `cmake --preset fuzz && cmake --build --preset fuzz --target nacar-fuzz && ctest --preset fuzz -L fuzz`. CI runs them for 60 seconds each on every pull request and for an hour each every night; see [fuzzing.md](reference/fuzzing.md).

## Tests

Every change ships with the tests that cover it. See the Tests section of [RULES.md](../RULES.md).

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
