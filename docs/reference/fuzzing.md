# Fuzzing

Spec section 19.1 asks for one libFuzzer target per parser. Each parser has one: `base-text-utf8` (UTF-8 text), `base-text-grapheme` (grapheme cluster boundaries), `base-json` (JSON text), `base-time-tzif` (TZif data), `base-time-packed-tzdata` (packed tzdata), `base-time-posix-tz` (POSIX TZ rules), `base-time-zone-name` (zone names), `base-time-zone-environment` (`TZ` and `TZDIR`), `base-time-tzdata-lookup` (zone lookup in packed tzdata), `base-time-instant` (`parseInstant`), `base-time-civil-date` (`parseCivilDate`), `base-time-civil-time` (`parseCivilTime`), `base-time-to-instant` (`TimeZone::toInstant`), `base-money-parse` (`parseMoney`), `base-locale-plural` (CLDR plural operands and categories), `base-locale-format` (locale tags, skeletons and list items given to the locale formatter, on the invariant and the system backend), `compiler-syntax-lex` (the `.nac` lexer, which builds the lossless tree and checks the round trip), `compiler-syntax-parse` (the `.nac` parser, see below), `compiler-check` (the `.nac` checker on each parsed input, with the semantic model's limits checked), `text-font-load` (font files: `FontFace::load`, then `shapeRun` and `rasterizeGlyph`), `text-paragraph` (`layoutParagraph` on random bytes, which pick the size, width and direction, then the caret, hit test and selection queries on the result) and `cli-manifest-parse` (`parseManifest`, the `nacar.toml` parser). The same section sets the budget: 60 seconds per target on each pull request, and 1 hour per target each night. The targets are built only by the `fuzz` preset (clang, Debug, `NACAR_FUZZ=ON`, AddressSanitizer and UBSan). Each target calls `LLVMFuzzerTestOneInput`, the entry point that [ADR 0003](../decisions/0003-libfuzzer-entry-point.md) keeps.

## What runs when

| Trigger | Job in `.github/workflows/ci.yml` | Seconds per target |
|---|---|---|
| Pull request, and push to `main` | `fuzz smoke (60 s per target)` | 60 |
| Every day at 02:41 UTC, on the repository `David-Acme/nacar` only, never on forks | `fuzz nightly (1 h per target)` | 3600 |

Both jobs run in the `archlinux:latest` container. They build the `nacar-fuzz` target and run `ctest --preset fuzz -L fuzz --parallel 4`. The other CI jobs do not run on the nightly schedule. Four targets run at a time, so the nightly run takes about `ceil(targets / 4)` hours. The job limit is 330 minutes.

The budget is the CMake cache variable `NACAR_FUZZ_SECONDS`, which defaults to 60. Set it at configure time:

```sh
cmake --preset fuzz -DNACAR_FUZZ_SECONDS=10
cmake --build --preset fuzz --target nacar-fuzz --parallel 4
ctest --preset fuzz -L fuzz --parallel 4
```

Each target is a ctest test named `fuzz-<target>` with the label `fuzz`. The normal presets do not register or build these tests.

## compiler-syntax-parse

`compiler-syntax-parse` calls `nacar::syntax::parse` on each input and checks that:

- `parse` succeeds exactly when the input is at most `MAX_SOURCE_BYTES`;
- the root's text equals the input, so every byte is kept;
- there are at most `MAX_PARSE_DIAGNOSTICS` diagnostics, and each has a code from `nacar::syntax_errors`.

Its seeds are in `tests/fuzz/corpus/compiler-syntax-parse/`: the section 8 Switch example, a missing closing brace, a stray token, an open expression, nested parentheses, and a byte-order mark at the start and one inside the file.

It is built with the rest of `nacar-fuzz`, and ASan and UBSan are on, as for every target. To run it alone for 300 seconds:

```sh
cmake --preset fuzz -DNACAR_FUZZ_SECONDS=300
cmake --build --preset fuzz --target nacar-fuzz --parallel 2
ctest --preset fuzz -R '^fuzz-compiler-syntax-parse$' --output-on-failure
```

## What a failure means

A test fails when the target:

- crashes, or a sanitizer reports an error (ASan and UBSan stop at the first report);
- leaks memory at exit (LeakSanitizer);
- takes more than 10 seconds on one input (`-timeout=10`);
- runs past its budget plus 300 seconds (the ctest timeout).

The failing input is written to `build/fuzz/tests/fuzz/<target>/artifacts/`. The file name starts with `crash-`, `leak-`, `timeout-` or `slow-unit-`. New corpus entries go to `build/fuzz/tests/fuzz/<target>/corpus/`. The committed corpus in `tests/fuzz/corpus/<target>/` is read but never written.

## Reproduce a CI crash locally

When the job fails it uploads the artifact `fuzz-crashes-<event>`. It holds `tests/fuzz/<target>/artifacts/` and `Testing/Temporary/LastTest.log`, with paths relative to `build/fuzz`. Unzip it, then run the target on the file:

```sh
cmake --preset fuzz
cmake --build --preset fuzz --target nacar-fuzz --parallel 4
build/fuzz/tests/fuzz/nacar-fuzz-base-text-utf8 path/to/crash-<hash>
```

Running the binary with a file argument runs that one input and reports the sanitizer output. To rerun a whole target, use `ctest --preset fuzz -L fuzz -R fuzz-base-text-utf8 --output-on-failure`.

## Add a target

1. Write `tests/fuzz/<module>-<subject>-fuzz.cc` with `extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size)`.
2. Add one line to `tests/fuzz/CMakeLists.txt`:

   ```cmake
   nacar_fuzz_target(NAME <module>-<subject> SOURCES <module>-<subject>-fuzz.cc DEPENDS nacar::<layer>)
   ```

3. Commit a few small seed inputs in `tests/fuzz/corpus/<module>-<subject>/`.

The helper registers the ctest test, the label, the time budget and the artifact folder. A target whose headers live outside `src/` also adds its include directory after the helper line, guarded by `NACAR_FUZZ` because the helper creates no target without it. `cli-manifest-parse` does this for `tools/`.
