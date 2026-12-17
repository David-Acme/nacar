# Coverage gate

The coverage gate enforces rule T1 of the framework proposal: every unit ships with its test, and
the core meets a line threshold and a branch threshold. The gate reads a summary written by
`llvm-cov export -summary-only` and checks the total over the core. The script is
`cmake/nacar-check-coverage.cmake`, and the thresholds are in `cmake/nacar-coverage-thresholds.cmake`.
The `coverage` job in `.github/workflows/ci.yml` runs the gate on pushes to `main` and on pull requests.

## What is counted

The gate counts a file when its path starts with `<source root>/src/`. That covers the sources and the
private headers next to them. Everything else is left out:

- `tests/`, `tools/` and `examples/`.
- Generated files under the build tree, and system or Conan headers.
- Public headers under `include/nacar/`. Only `src/` is counted, so header code under `include/`
  does not change the numbers.
- Platform files that are not compiled on the measuring host. On Linux, a `*-windows.cc`,
  `*-apple.cc` or `*-android.cc` file is absent from the summary, so it is not counted. Each
  platform's own run measures its files.

A header that no compiled code instantiates does not appear in the summary either, so its lines are
not counted.

The gate sums the covered and total counts of the counted files. It does not average the percentages,
so a large file weighs as much as its size says. The module rows, the total and the thresholds all come
from these sums.

## Thresholds

`cmake/nacar-coverage-thresholds.cmake` holds both values:

| Metric | Threshold | Variable |
|---|---|---|
| Lines | 90 % | `NACAR_COVERAGE_LINE_THRESHOLD` |
| Branches | 80 % | `NACAR_COVERAGE_BRANCH_THRESHOLD` |

The gate includes that file and does not take the thresholds as `-D` arguments, so a command line
or a CI job cannot lower them. Changing a threshold is a change to that file, and it shows in review.

The comparison is exact integer arithmetic: a metric passes when `covered * 100 >= threshold * count`.
The percentages in the output are rounded down to hundredths, so `90.00%` printed by the gate is at
least 90 %.

## Local run

These commands run the whole suite under the `coverage` preset (clang, source-based coverage) and then
the gate. They assume the Conan folder from [CONTRIBUTING.md](../../CONTRIBUTING.md) exists. Use a
fresh `build/coverage`: the gate counts every `nacar-*` executable and every `libnacar.so` in the
build folder, so a binary left over from an older build would be counted too.

```sh
cmake --preset coverage
cmake --build --preset coverage --parallel 2
mkdir -p build/coverage/profiles
rm -f build/coverage/profiles/*.profraw
LLVM_PROFILE_FILE="$PWD/build/coverage/profiles/%p-%m.profraw" ctest --preset coverage --parallel 2
llvm-profdata merge -sparse build/coverage/profiles/*.profraw -o build/coverage/coverage.profdata
cmake -DBUILD_DIR=build/coverage -DOUTPUT=build/coverage/objects.txt -P cmake/nacar-coverage-objects.cmake
args=()
while IFS= read -r object; do args+=(-object "$object"); done < build/coverage/objects.txt
llvm-cov export -summary-only -instr-profile=build/coverage/coverage.profdata "${args[@]}" > build/coverage/summary.json
cmake -DJSON=build/coverage/summary.json -DSOURCE_ROOT="$PWD" -P cmake/nacar-check-coverage.cmake
```

- `cmake/nacar-coverage-objects.cmake` lists the objects that `llvm-cov` reads: every file named
  `nacar-<name>` without a dot, and `libnacar.so`, outside `CMakeFiles/`. A new test executable is
  counted without an edit. `libnacar.so` is needed because the C ABI code (`src/capi/`) lives in
  that shared library, not in the test executables.
- The list also contains `nacar-hello`, a Rust binary with no coverage data. `llvm-cov` skips it
  and exits 0, so it adds nothing to the numbers.
- `llvm-cov` takes every object, so a line that one test binary covers counts even when another binary
  compiled it. Use `llvm-profdata` and `llvm-cov` from the same LLVM as the clang that built the preset
  (LLVM 23.1.5 in CI).
- `llvm-cov` prints `warning: 216 functions have mismatched data` on the full suite (LLVM 23.1.5, commit
  7f6da9a). The warnings come from 57 objects, and they have two causes:
  - 214 placeholders. Clang writes a coverage record with hash 0 for an inline or template function that
    the translation unit does not define. LLVM's review D20286 describes these placeholders for unused
    inline functions. The merged profile holds the emitted copy of the same name from another binary, with
    a non-zero hash. `llvm-cov` pairs them by name, sees different hashes and skips the placeholder. The
    placeholder has no executed code, so skipping it removes no line: the lines are counted through the
    emitting copy.
  - 3 `main` functions, in `nacar-bench-frame`, `nacar-bench-scene` and `nacar-bench-hit` (the last was added after
    this section was measured). The suite never runs them, so the profile has no record for their `main` hash.
    None is in `src/`.
- No function has two different non-zero hashes across translation units, so the warnings are not an ODR
  violation. `main` is the only name with one hash per program.
- Some emitted functions also have hash 0 in the object and in the profile (`log::configure` is one). The
  hashes agree, so `llvm-cov` counts them.
- Twenty of the skipped records are in `src/`, in three headers: `src/base/time/binary-reader.hxx`
  (`readI32`, `readI64`), `src/scene/geometry.hxx` (two `contains` overloads) and
  `src/runtime/reactive/frozen-graph.hxx` (`FrozenGraph::kind`). Each of those functions has an emitting
  copy in other objects, and no function is missing from every object that contains it.
- A function that several binaries emit has one profile record, so its counts in each object are the sum
  over the binaries that ran that body. `scene::contains(Edges, Point)` reports 5221032 for its first region
  in each of its emitters: 2315872 (`nacar-test-scene-alloc`) + 2905115 (`nacar-test-scene-property`) + 45
  (`nacar-test-scene`). The gate reads covered and total lines per file from the merged profile, so a line
  is covered when any binary ran it.
- To get the counts of one binary alone, group the raw profiles by the binary ID they carry, shown by
  `llvm-profdata show --binary-ids <file>`, and merge each group. Every raw profile names one binary, and
  every ID matches an object of the export.

## Reading the output

The gate prints these lines, in this order. The numbers below are from the run that set the baseline
for this change, and they change as the code does:

```
-- coverage of the core (<root>/src/*): 42 files
-- src/base/async: lines 176/178 98.87%, branches 35/36 97.22%
...
-- src/capi: lines 87/87 100.00%, branches 47/47 100.00%
-- total: lines 2876/2912 98.76%, branches 1287/1313 98.01%
-- lowest line coverage:
--   src/base/id/secure-random.cc: lines 12/14 85.71%
...
-- coverage gate passed: line 98.76% (threshold 90%), branch 98.01% (threshold 80%)
```

- A module row is one folder of `src/`, with the covered and total counts of each metric.
- The total row is the sum over the counted files, not an average of the module rows.
- The lowest-line list has the ten files with the lowest line percentage. A file with no line regions
  is left out of that list.
- When a metric is below its threshold, the gate fails and names the metric, its value and its
  threshold, for example `line coverage 89.10% is below the threshold 90%`. Both metrics are reported
  when both fail.

The gate also fails, with its own message, when:

- the summary file does not exist (`coverage summary does not exist`);
- the file is not valid JSON or not an llvm-cov export summary (`is not an llvm-cov export summary`);
- no file under `<source root>/src/` is in the summary (`no file under <root>/src/`). This usually means a
  wrong `SOURCE_ROOT` or a missing `-object`;
- the counted files have no line regions or no branch regions, so no percentage can be taken.

## Tests

The gate has tests in `tests/gates/CMakeLists.txt`, named `gate-coverage-*`. They run the script on
planted summaries in `tests/gates/coverage/` through `tests/gates/coverage-check.cmake`, which checks
the exit code and the message:

| Test | Summary | Expected |
|---|---|---|
| `gate-coverage-pass` | a core above both thresholds, plus a test file and a system header with no coverage that must not count | exit 0 |
| `gate-coverage-fail-line` | lines 90/101 (89.10 %), branches 101/101 | the line message |
| `gate-coverage-fail-branch` | lines 200/200, branches 80/101 (79.20 %) | the branch message |
| `gate-coverage-fail-no-core` | no file under `src/` | `no file under` |
| `gate-coverage-fail-malformed` | truncated JSON | `is not an llvm-cov export summary` |
| `gate-coverage-fail-missing` | the file does not exist | `coverage summary does not exist` |
| `gate-coverage-objects` | the object listing of the build tree | lists `nacar-test-base-error` |

The line and branch fixtures are built so that the average of the per-file percentages would pass where
the sum fails, so a switch from sums to averages makes them fail.
