# Contributing to nacar

This file says how to build nacar, what a change needs and how to send it.
The rules for the code are in [RULES.md](../RULES.md). Read them before you write code.

## Build

Install Conan 2, CMake 3.28 or later, Ninja and ccache. Some dependencies are not on Conan Center yet (tomlplusplus 3.5.1, for one). Their recipes live in `conan/recipes`, a local recipes index. Register it once from the repository root:

```sh
conan remote add --force nacar-recipes ./conan/recipes --type=local-recipes-index
```

Conan stores that path as an absolute path. Run the command again with `--force` from each clone or worktree you build from; the CI jobs do this before every install. Then install the dependencies once:

```sh
conan install . --output-folder=build/conan-debug --build=missing -s build_type=Debug -s compiler.cppstd=20
conan install . --output-folder=build/conan-release --build=missing -s build_type=Release -s compiler.cppstd=20
```

The dependencies are declared in `conanfile.py`.

Configure, build and test with a preset:

```sh
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

The Linux presets are `debug`, `clang-debug`, `asan`, `tsan`, `coverage`, `fuzz`, `release` and `clang-release`. Build and test the presets that your change can affect. The other platforms have their own presets in [CMakePresets.json](../CMakePresets.json).

## Gates and clang-tidy

A change must pass the gates and the lint checks that CI runs (see `.github/workflows/ci.yml`):

- `nacar-gate comments`, `nacar-gate banned`, `nacar-gate layout`, `nacar-gate log-content`, `nacar-gate licenses`, `nacar-gate deps` and `nacar-gate includes` on the repository. The log content gate is described in [the log content gate reference](reference/gates/log-content.md), the licenses gate in [the licenses gate reference](reference/gates/licenses.md), the dependency gate in [the deps gate reference](reference/gates/deps.md), and the includes gate in [the includes gate reference](reference/gates/includes.md). A new dependency needs its record in `licenses/third-party.txt` before it merges.
- The clang-format check: `cmake -DCLANG_FORMAT="$(command -v clang-format)" -DROOT="$PWD" -P cmake/nacar-check-format.cmake`.
- clang-tidy: `cmake --preset clang-debug && cmake --build --preset clang-debug --target tidy`. The target starts one clang-tidy process per core and ignores the build's `-j`, because `run-clang-tidy` schedules its own processes. To share the machine with other builds, configure with `-DNACAR_TIDY_JOBS=<count>`.
- The coverage gate, which checks the line and branch thresholds of the core: see [the coverage gate reference](reference/gates/coverage.md).
- The fuzz targets, when a change touches a parser: `cmake --preset fuzz && cmake --build --preset fuzz --target nacar-fuzz && ctest --preset fuzz -L fuzz`. CI runs them for 60 seconds each on every pull request and for an hour each every night; see [fuzzing.md](reference/fuzzing.md).

UTF-16 is allowed only in `-windows.cc` and `-icu.cc` files (the rule is in [RULES.md](../RULES.md)). The Win32 wide-character API and the ICU C ABI take UTF-16, so the code that calls them, or fakes them, must speak UTF-16. The banned gate applies that rule by file suffix, and headers stay UTF-16-free. The fake ICU library in `tests/support/foreign/fake-icu.cc` is an `-icu.cc` file for this reason: a fake of ICU's C ABI has to take UTF-16 too. Its header `fake-icu.hxx` stays in `tests/support/` and stays UTF-16-free. The foreign-API headers in `tests/support/foreign/` have no UTF-16 identifiers at all, so `icu-api.hxx` spells ICU's `UChar` as `uint16_t`, which ICU documents as its `UCHAR_TYPE` configuration.

`tests/support/foreign/` holds the upstream C prototypes of the fontconfig fake (`fontconfig-api.hxx`, included as a system header) and the fakes that define them. The ICU prototypes live in `src/base/locale/foreign/icu-api.hxx`, because the production ICU backend needs the same upstream types; both the backend and the fake include it as a system header. Its own `.clang-tidy` turns off only `misc-const-correctness.AnalyzeParameters`. Each definition there must keep the exact parameter types that upstream declares: a parameter made `const` would change the function type, so the definition would become a silent overload and the upstream symbol would stay undefined. Local variables, pointers and references are still analysed in that folder.

## Tests

Every change ships with the tests that cover it. See the Tests section of [RULES.md](../RULES.md).

Test data is embedded, not read from a host path (Android and iOS run the binary elsewhere): list it in `nacar_embed_files` in `tests/unit/CMakeLists.txt`, and an edit to a listed file regenerates the table at the next build.

`tests/alloc/` has its own `.clang-tidy` that turns off only `cppcoreguidelines-no-malloc` and `cppcoreguidelines-owning-memory`, because its global counting `operator new` and `operator delete` must call `malloc` and `free`; nothing outside that folder links the counter. Its header is `tests/support/allocation-counter.hxx`, so tests include it as `"allocation-counter.hxx"` from that root.

### Property tests

A property test checks an invariant over generated inputs instead of a few hand-picked ones. The property tests are `tests/unit/{module}-{subject}-property-test.cc`. The helper is in `tests/support/`: `property.hxx` runs a property and `property-generators.hxx` makes the inputs, biased toward edge values (the int64 limits and their neighbours, powers of two, every currency's minor units, UTF-8 of every length class and invalid sequences, dates near month, year, leap-year and era boundaries).

Each property is one Catch2 `TEST_CASE` that calls `checkProperty` with a fixed seed. A property runs 1,000 cases by default, so `ctest` is deterministic and quick. The generator is `nacar::test::SeededRandom`, not a standard distribution, so a seed replays the same cases on every toolchain, including Wine. Shrinking is not implemented: a failure reports the input as generated.

Run a longer search by setting the case count, then run the test binary:

```sh
NACAR_PROPERTY_CASES=100000 ./build/debug/tests/unit/nacar-test-base-money-property
```

A failing property prints its name, the failing case number, the seed, the input and a replay command. The replay runs the same cases in the same order up to the failing one. Replace `<seed>` and `<case>` with the values from the message, and select the `TEST_CASE` by its name:

```sh
NACAR_PROPERTY_SEED=<seed> NACAR_PROPERTY_CASES=<case> ./build/debug/tests/unit/nacar-test-base-money-property "<TEST_CASE name>"
```

To add a property:

1. Add a generator to `property-generators.hxx` if no existing one fits.
2. Write a check that returns `std::nullopt` when the property holds and a message with the input when it does not. When arithmetic can overflow, compare against an oracle built on `nacar::wide` (the repo's 128-bit helper). Do not use `__int128`, which MSVC lacks.
3. Add a `TEST_CASE` that calls `checkProperty(PropertySpec{.name, .seed, .generate, .check})`. Give it a seed no other test in the binary uses.
4. Add the source list to `tests/unit/CMakeLists.txt` with `../support/property.cc` and the include directory `tests/support`, as the existing property targets do.

### Time zone of a test run

`NACAR_TEST_TZ` sets the `TZ` variable of every registered test. Leave it empty to inherit the zone of the shell, give a zone name such as `Pacific/Kiritimati`, or give `random`. With `random`, configure picks one zone from the list in [cmake/nacar-test-tz.cmake](../cmake/nacar-test-tz.cmake) and prints it with its seed:

```
-- Test time zone: Pacific/Kiritimati (NACAR_TEST_TZ=random, NACAR_TEST_TZ_SEED=20261215100011)
```

To replay a run, configure with the same seed and the same preset, then build and test:

```sh
cmake --preset debug -DNACAR_TEST_TZ=random -DNACAR_TEST_TZ_SEED=20261215100011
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
