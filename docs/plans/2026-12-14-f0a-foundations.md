# F0-A Foundations Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the repository, build system, gates and the complete `nacar::base` layer (errors, time, time zones, text, money, ids, async, logging, validation) plus the first C ABI slice callable from C and Rust, all strictly tested.

**Architecture:** One CMake project with Conan 2 dependencies. Public headers live in `include/nacar/`, private code in `src/<layer>/`, each folder is a module built by `nacar_module()`. Every module is a static library compiled without exceptions or RTTI; errors travel as `nacar::Result<T>`. The runtime ABI is a C shared library (`libnacar`) wrapped by a header-only C++ layer.

**Tech Stack:** C++20 (GCC 16, Clang 23), CMake 3.28+, Ninja, Conan 2 (tl-expected 1.2.0, fmt 12.2.1, utf8proc 2.12.0, Catch2 3.16.1), clang-tidy/clang-format 23, ASan/UBSan/TSan, libFuzzer, llvm-cov, Rust (cargo + bindgen) for the ABI test.

**Status:** F0 closed with "go" by the owner on 2026-12-15.

**Spec:** the nacar v2 proposal, kept in the owner's research notes outside this repository (§4 rulebook, §6 ABI, §7 base, §24 layout, §28 decisions), and `RULES.md` in this repository.

## Global Constraints

- C++20 only: `CMAKE_CXX_STANDARD 20`, extensions off; library code builds with `-fno-exceptions -fno-rtti`.
- Warning flags from `cmake/nacar-warnings.cmake` with `-Werror`; zero clang-tidy diagnostics with the repository `.clang-tidy`; clang-format clean with the repository `.clang-format`.
- No comments in C, C++ or CMake files; no `NOLINT`.
- No `[[nodiscard]]` on functions. Only types carry it (`tl::expected`, `nacar::Task`).
- Naming: types PascalCase; functions, variables, parameters, enumerators lowerCamelCase; private members end in `_`; constants and constexpr variables UPPER_SNAKE; namespaces lower_case; files kebab-case `.hxx`/`.cc`; unit tests `tests/unit/{module}-{subject}-test.cc`.
- Errors: `nacar::Result<T>`; catalogs `inline constexpr ErrorDefinition` in `namespace nacar::<module>_errors`, code `"<module>.<kebab-name>"`, English message. No `throw`/`try`/`catch` anywhere, tests included (nothing in nacar throws).
- Banned: C casts, `typedef` (C++), `NULL`, C arrays, `std::bind`, printf family, `<iostream>`, `std::endl`, `std::regex`, `std::future`, `std::async`, `time_t`, `std::tm`, `localtime*`, `gmtime*`, `strftime`, `mktime`, `rand`, `goto`, preprocessor conditionals and macros except `NACAR_` macros, the ABI header guards in `include/nacar/nacar.h`, and Catch2 macros in `tests/`. `std::chrono::system_clock::now()` only in `src/base/time/system-clock.cc`.
- Platform-specific code goes in separate files chosen by CMake (`*-linux.cc`, `*-windows.cc`, `*-apple.cc`), never `#ifdef`. In this plan only Linux files are written; CMake stops with `FATAL_ERROR` on other platforms where a file is missing.
- 3+ parameters → a parameter struct with designated initializers naming every field. Dependencies are injected by reference through a `Dependencies` struct.
- Dependencies allowed: tl-expected, fmt, utf8proc (base-text only), Catch2 (tests only), the C++ standard library, POSIX/Linux system calls in `*-linux.cc`. Anything else needs the auditor.
- Every public function has tests, every error path has a test, and every task adds the edge cases listed in its section.

## Review Focus

1. Time-zone transitions: a local time that does not exist (DST gap) or exists twice (DST fold), and days that do not start at midnight (America/Santiago 2022-09-11 starts at 01:00 local = 04:00Z). Owned by A1.
2. Malformed text everywhere a string enters: invalid UTF-8, overlong encodings, surrogates, truncated sequences, empty strings, trailing garbage. Owned by A2, T0 (instant/date parsing), A3 (money parsing), A4 (uuid parsing), A7 (validation).
3. Integer overflow at `INT64_MIN`/`INT64_MAX` in money arithmetic, multiplication and allocation. Owned by A3.
4. Coroutine lifetimes: a coroutine that stops early (error propagation or cancellation) must destroy its frame and run its locals' destructors exactly once; no leaks and no use-after-free when work completes on another thread. Owned by A5.
5. Concurrency: ids generated from many threads stay unique and ordered per thread; logging from many threads never interleaves lines. Owned by A4 and A6.

## Process (every implementer)

- Work only in your worktree `../nacar-wt/<task>` (next to the main checkout) on branch `<task>`. Never touch other worktrees or the main checkout. No `sudo`, no global installs, never change git config. Do not spawn subagents.
- Research on the internet (WebSearch/WebFetch) whenever something is ambiguous; cite what you used in your report.
- Build only your targets and limit parallelism: `cmake --build --preset <p> -j 2 --target <your test targets>`, `ctest --preset <p> -j 2 -R <your tests>`. The machine (16 cores, 30 GB) is shared by 10 agents: never use more than `-j 2`, and never build all targets.
- Conan output folders are prepared for you as `build/conan-debug` and `build/conan-release` (symlinks). Do not run `conan install`.
- Commit small and often (conventional commits). Every commit message ends with:
  the `Co-Authored-By:` and `Claude-Session:` lines your own environment gives you (name the model that actually wrote the code).
- Stage files by name. Never commit `build/`.
- Before reporting, run and paste: `debug`, `clang-debug` and `asan` builds+tests of your targets (A5 and A4 and A6 also `tsan`); `clang-tidy --quiet -p build/clang-debug --header-filter='.*/(include|src)/.*' <your .cc files>` with zero output; `clang-format --dry-run -Werror <your files>`; `grep -rn '//\|/\*\|nodiscard' <your files>` with no output.
- Coverage: build your test targets with the `coverage` preset, run them with `LLVM_PROFILE_FILE=build/coverage/%p.profraw`, then `llvm-profdata merge -sparse build/coverage/*.profraw -o build/coverage/merged.profdata` and `llvm-cov report -instr-profile=build/coverage/merged.profdata -show-branch-summary <test binary> [-object <other test binary>...] <your src .cc files>`. Lines must be at least 95% and every missed branch must be explained or tested. Paste the table.
- Mutation self-check: for each parser or arithmetic function, delete one condition or flip one comparison, rebuild, and confirm a test fails; revert. The auditor runs its own mutants and rejects suites that let them survive.
- Report with evidence: file list, commands, real output, what you could not do.

## Shared interfaces produced by T0 (already on main)

- `nacar::ErrorDefinition{std::string_view code; std::string_view message;}`, `nacar::FieldError{std::string field; const ErrorDefinition* rule;}` (owned, so validation can build paths such as `lines[2].amount`; `FieldError` and `Error` have defaulted `operator==`, comparing definitions by address; `ErrorDefinition` has no `operator==`, its identity is its address), `nacar::Error{const ErrorDefinition* definition; std::string detail; std::vector<FieldError> fields;}`, `bool nacar::is(const Error&, const ErrorDefinition&)` — `<nacar/base/error/error-definition.hxx>`.
- `template <typename T> using nacar::Result = tl::expected<T, Error>;`, `tl::unexpected<Error> nacar::fail(const ErrorDefinition&, std::string detail = {})` — `<nacar/base/error/result.hxx>`.
- `nacar::Duration` (= `std::chrono::milliseconds`), `nacar::Instant` (= `sys_time<Duration>`), `nacar::SteadyTime`, `instantFromEpochMs`, `epochMs`, `Result<std::string> formatInstant(Instant)` (`time.instant-out-of-range` outside years 0000–9999 UTC), `Result<Instant> parseInstant(std::string_view)` (RFC 3339 profile: `T`/`t`, `Z`/`z` or `±HH:MM`, 1–9 fraction digits truncated to ms, no leap second, result must stay inside 0000–9999) — `<nacar/base/time/instant.hxx>`.
- `nacar::CivilDate` (= `year_month_day`), `Result<CivilDate> parseCivilDate(std::string_view)`, `Result<std::string> formatCivilDate(CivilDate)` (`time.invalid-date` when `!ok()` or the year is outside 0..9999), `constexpr CivilDate nextDay(CivilDate)` — `<nacar/base/time/civil-date.hxx>`.
- `nacar::Clock` (`now()`, `steady()`), `nacar::SystemClock` — `<nacar/base/time/clock.hxx>`; `nacar::test::ManualClock` (`advance(Duration)`) — `<nacar/test/manual-clock.hxx>`.
- `nacar::time_errors::{INVALID_DATE, NONEXISTENT_LOCAL_TIME, INVALID_INSTANT, INSTANT_OUT_OF_RANGE}`.
- CMake: `nacar_module(NAME <n> [INTERFACE] SOURCES ... DEPENDS ...)` → `nacar::<n>`; `nacar_unit_test(NAME <n> SOURCES ... DEPENDS ...)` → `nacar-test-<n>`; presets `debug`, `clang-debug`, `asan`, `tsan`, `coverage`, `release`, `clang-release` (release presets use LTO and gc-sections); hardening from `cmake/nacar-hardening.cmake` (`_GLIBCXX_ASSERTIONS` in every config, so out-of-range `operator[]` aborts; FORTIFY=3 in optimized non-sanitizer configs).

---

### Task A1: Time zones and civil time (`base-time`)

**Files:** Create `include/nacar/base/time/civil-time.hxx`, `src/base/time/civil-time.cc`, `include/nacar/base/time/time-zone.hxx`, `src/base/time/time-zone.cc`, `src/base/time/chrono-time-zone.hxx`, `src/base/time/chrono-time-zone.cc`, `include/nacar/test/fixed-zone.hxx`, `src/base/time/fixed-zone.cc`, tests `tests/unit/base-civil-time-test.cc`, `tests/unit/base-time-zone-test.cc`, `tests/unit/base-fixed-zone-test.cc`. Modify `include/nacar/base/time/time-errors.hxx`, `src/base/time/CMakeLists.txt`, `tests/unit/CMakeLists.txt` (add the tests to `nacar-test-base-time`).

**Interfaces (Produces):**
- `using CivilTime = std::chrono::hh_mm_ss<std::chrono::minutes>;` `Result<CivilTime> parseCivilTime(std::string_view text)` (exactly `HH:MM`, 00:00–23:59), `Result<std::string> formatCivilTime(CivilTime time)` (`time.invalid-time` when negative or 24:00 or later, since `hh_mm_ss` can hold `25:00`; add `INVALID_TIME` with code `time.invalid-time` to `time-errors.hxx`).
- `enum class Ambiguity { earliest, latest, reject };` `struct ToInstantInput { CivilDate date; CivilTime time; Ambiguity ambiguity = Ambiguity::earliest; };`
- `class TimeZone` with `virtual ~TimeZone() = default;` and pure virtual const members: `std::string_view name()`, `Result<Instant> toInstant(const ToInstantInput& input)`, `Instant startOfDay(CivilDate date)`, `CivilDate dateOf(Instant instant)`, `CivilTime timeOf(Instant instant)`, `std::chrono::minutes offsetAt(Instant instant)`.
- `const TimeZone& systemTimeZone();` `Result<const TimeZone*> findTimeZone(std::string_view ianaName);`
- `nacar::test::FixedZone final : public TimeZone` with `explicit FixedZone(std::chrono::minutes offset)`; name `UTC`, `UTC+05:30`, `UTC-05:00`.
- Errors: `AMBIGUOUS_LOCAL_TIME` (`time.ambiguous-local-time`), `UNKNOWN_TIME_ZONE` (`time.unknown-time-zone`), `INVALID_TIME` (`time.invalid-time`).

**Decisions:**
- The backend wraps `const std::chrono::time_zone*` from libstdc++/MSVC tzdb. Never call `locate_zone`: it throws on unknown names and our code has no exceptions. Search `std::chrono::get_tzdb().zones` and `.links` (both sorted by name) with `std::ranges::lower_bound`, resolve link targets (follow chains up to 8 hops). `get_tzdb()` and `current_zone()` do not throw in libstdc++ (they fall back to UTC).
- `toInstant`, `startOfDay` use `time_zone::get_info(local_time)` (`local_info::unique` / `nonexistent` / `ambiguous`), never `to_sys` (it throws). Gap → `NONEXISTENT_LOCAL_TIME`. Fold → earliest/latest per `Ambiguity`, `reject` → `AMBIGUOUS_LOCAL_TIME`. `startOfDay` on a day whose midnight is in a gap returns the instant the gap ends; on a fold returns the earliest.
- `dateOf`/`timeOf` floor (instants before 1970 must work).
- Zone objects are created once and cached (`findTimeZone` returns a pointer that lives until process exit); the cache is thread-safe.

- [ ] **Step 1: Write the failing tests** with these exact expectations (verified with `zdump` on tzdata 2026f):
  - `America/New_York`, 2026-03-08 02:30 → error `NONEXISTENT_LOCAL_TIME`; 2026-11-01 01:30 earliest → `2026-11-01T05:30:00.000Z`, latest → `2026-11-01T06:30:00.000Z`, reject → `AMBIGUOUS_LOCAL_TIME`; 2026-12-14 09:15 → `2026-12-14T14:15:00.000Z`.
  - `America/Santiago` `startOfDay(2022-09-11)` → `2022-09-11T04:00:00.000Z`; `startOfDay(2022-04-02)` → `2022-04-02T03:00:00.000Z`.
  - `dateOf`/`timeOf` for `2026-12-15T03:59:00.000Z` in New York → 2026-12-14, 22:59; `offsetAt` → −300 min in December, −240 in July.
  - `findTimeZone("US/Eastern")` (link) resolves to a zone whose `toInstant` matches New York; `findTimeZone("Not/AZone")` and `findTimeZone("")` → `UNKNOWN_TIME_ZONE`; two lookups of the same name return the same pointer.
  - `systemTimeZone().name()` is not empty.
  - `FixedZone{-5h}`: name `UTC-05:00`, `startOfDay(2026-12-14)` → `2026-12-14T05:00:00.000Z`, `toInstant` never ambiguous, `dateOf` of `1969-12-31T23:30:00.000Z` with `FixedZone{0min}` → 1969-12-31.
  - `parseCivilTime`: accepts `00:00`, `23:59`; rejects `24:00`, `12:60`, `1:00`, `12:00:00`, ` 12:00`, `` → `INVALID_TIME`; round trip.
- [ ] **Step 2: Run** `ctest --preset debug -R base-time` → the new tests fail (do not compile).
- [ ] **Step 3: Implement** the interfaces above.
- [ ] **Step 4: Run** the checks in "Process" (debug, clang-debug, asan, tidy, format) → all green.
- [ ] **Step 5: Commit.**

### Task A2: Text (`base-text`) and fuzzing infrastructure

**Files:** Create `include/nacar/base/text/{utf8,normalize,number,ascii,text-errors}.hxx`, `src/base/text/{utf8,normalize,ascii}.cc`, `src/base/text/CMakeLists.txt`, tests `tests/unit/base-text-{utf8,normalize,number,ascii}-test.cc`, fuzz targets `tests/fuzz/base-text-utf8-fuzz.cc`, `tests/fuzz/CMakeLists.txt`. Modify `src/base/CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, `cmake/nacar-module.cmake` (add `nacar_fuzz_target`), `CMakePresets.json` (add `fuzz`).

**Interfaces (Produces):**
- `bool isValidUtf8(std::string_view text);` `struct DecodedCodePoint { char32_t value; std::size_t size; };` `std::optional<DecodedCodePoint> decodeUtf8(std::string_view text);` (first code point; `nullopt` when empty or invalid), `std::size_t countCodePoints(std::string_view text);` (valid input: code points; each invalid byte counts as one), `Result<void> appendUtf8(std::string& out, char32_t value);` (rejects surrogates and values > 0x10FFFF with `INVALID_CODE_POINT`).
- `Result<std::string> normalizeNfc(std::string_view text);` `Result<std::string> foldCase(std::string_view text);` (NFC + Unicode case folding, via utf8proc; invalid UTF-8 → `INVALID_UTF8`).
- `template <typename T> requires ((std::integral<T> && !std::same_as<T, bool>) || std::floating_point<T>) std::optional<T> toNumber(std::string_view text);` — whole input must be consumed, no leading `+`, no whitespace, unsigned rejects `-`, floating rejects `inf`/`nan` and non-finite results.
- `std::string_view trimAscii(std::string_view text);` `bool equalsIgnoreAsciiCase(std::string_view left, std::string_view right);` `std::string toLowerAscii(std::string_view text);`
- Errors `nacar::text_errors::{INVALID_UTF8 ("text.invalid-utf8"), INVALID_CODE_POINT ("text.invalid-code-point"), NORMALIZATION_FAILED ("text.normalization-failed")}`.
- CMake `nacar_fuzz_target(NAME <n> SOURCES ... DEPENDS ...)` → executable `nacar-fuzz-<n>` built only when `NACAR_FUZZ` is ON (clang, `-fsanitize=fuzzer,address,undefined`), plus a ctest `fuzz-<n>` running it for `-max_total_time=30` over `tests/fuzz/corpus/<n>/` (create the folder with a few seed files). Preset `fuzz` (clang, Debug, `NACAR_FUZZ=ON`, conan-debug toolchain).

**Decisions:** UTF-8 validity follows the Unicode standard Table 3-7 (well-formed byte sequences): reject overlongs, surrogates (ED A0..BF), > U+10FFFF (F4 90.., F5..FF), lone continuation bytes, truncated sequences. utf8proc options for NFC: `UTF8PROC_STABLE | UTF8PROC_COMPOSE`; for folding add `UTF8PROC_CASEFOLD`. Free utf8proc buffers (RAII with `std::unique_ptr` + `std::free`).

- [ ] **Step 1: Failing tests:** every case of Table 3-7 boundaries valid and invalid (at least: `C2 80`, `DF BF`, `E0 A0 80`, `ED 9F BF`, `EE 80 80`, `F0 90 80 80`, `F4 8F BF BF` valid; `C0 80`, `C1 BF`, `E0 80 80`, `ED A0 80`, `F0 80 80 80`, `F4 90 80 80`, `F5 80 80 80`, `80`, `E2 82` invalid); `decodeUtf8("€")` → U+20AC size 3; `countCodePoints("añ€😀")` = 4; `appendUtf8` of U+1F600 then decode round trip, U+D800 and U+110000 rejected; NFC of `"é"` → `"é"` (2 bytes), Hangul `"가"` → `"가"`, idempotent; `foldCase("Straße")` equals `foldCase("STRASSE")`; `toNumber<int>("-42")`, `"2147483648"` overflow → nullopt, `"+1"`, `" 1"`, `"1 "`, `""` → nullopt, `toNumber<unsigned>("-1")` → nullopt, `toNumber<double>("1e3")` = 1000, `"inf"`/`"nan"`/`"1e999"` → nullopt; ASCII helpers incl. empty and all-space strings.
- [ ] **Step 2: Run** → fail.
- [ ] **Step 3: Implement.** Fuzz target asserts: `isValidUtf8(s)` ⇔ decoding the whole string with `decodeUtf8` succeeds; for valid input `normalizeNfc` succeeds and is idempotent; for invalid input `normalizeNfc` returns `INVALID_UTF8`.
- [ ] **Step 4: Run** the Process checks plus `cmake --preset fuzz && cmake --build --preset fuzz -j 4 --target nacar-fuzz-base-text-utf8 && ctest --preset fuzz -R fuzz-` → passes 30 s without crashes.
- [ ] **Step 5: Commit.**

### Task A3: Money (`base-money`)

**Files:** Create `include/nacar/base/money/{currency,money,money-errors}.hxx`, `src/base/money/{currency,money,wide-integer}.cc`, `src/base/money/wide-integer.hxx`, `src/base/money/CMakeLists.txt`, tests `tests/unit/base-money-{currency,arithmetic,allocate,parse}-test.cc`. Modify `src/base/CMakeLists.txt`, `tests/unit/CMakeLists.txt`.

**Interfaces (Produces):**
- `struct Currency { std::string_view code; std::int32_t minorUnits; friend bool operator==(const Currency&, const Currency&) = default; };`
- `namespace nacar::currencies` with one `inline constexpr Currency` per code: ARS BHD BOB BRL CAD CHF CLF CLP CNY COP CRC DOP EUR GBP GTQ HNL HUF INR ISK JOD JPY KRW KWD MXN NIO OMR PAB PEN PYG TND USD UYU VES. Minor units from the official ISO 4217 list (SIX, published 2026-09-17): 0 for CLP ISK JPY KRW PYG; 3 for BHD JOD KWD OMR TND; 4 for CLF; 2 for the rest.
- `Result<Currency> findCurrency(std::string_view code);` (exact uppercase code).
- `struct Money { std::int64_t minor; Currency currency; friend bool operator==(const Money&, const Money&) = default; };` `struct Ratio { std::int64_t numerator; std::int64_t denominator; };`
- `Result<Money> add(Money left, Money right);` `Result<Money> subtract(Money left, Money right);` `Result<Money> negate(Money value);` `Result<Money> multiply(Money value, Ratio ratio);` `Result<std::vector<Money>> allocate(Money total, std::span<const std::int64_t> weights);` `Result<Money> parseMoney(std::string_view text, Currency currency);` `std::string formatMoneyPlain(Money value);`
- Errors `nacar::money_errors::{CURRENCY_MISMATCH, ARITHMETIC_OVERFLOW, INVALID_AMOUNT, UNKNOWN_CURRENCY, INVALID_RATIO, INVALID_WEIGHTS}` with codes `money.currency-mismatch`, `money.overflow`, `money.invalid-amount`, `money.unknown-currency`, `money.invalid-ratio`, `money.invalid-weights`.

**Decisions:**
- `multiply` computes `minor × numerator ÷ denominator` exactly with a portable 128-bit intermediate (`src/base/money/wide-integer.hxx`, no `__int128`, no compiler intrinsics) and rounds half to even; `denominator <= 0` → `INVALID_RATIO`; a result outside `int64` → `ARITHMETIC_OVERFLOW`.
- `allocate` uses the largest-remainder method: each share = floor(total × wᵢ ÷ Σw), then distribute the leftover units one by one to the largest remainders, ties to the lower index. Negative totals mirror positive ones. The parts always sum exactly to `total`. Empty weights, a negative weight or Σw = 0 → `INVALID_WEIGHTS`; Σw overflow → `ARITHMETIC_OVERFLOW`.
- `parseMoney`: `-?digits(.digits)?`; fraction digits ≤ `minorUnits` (fewer are padded, more → `INVALID_AMOUNT`, no rounding); no `+`, spaces, separators or exponent; `-0` → 0; out of range → `ARITHMETIC_OVERFLOW`. `formatMoneyPlain` prints `-12.34`, `0.05`, `1500` (CLP), `-0.0001`… (CLF), with exactly `minorUnits` fraction digits, and must handle `INT64_MIN`.

- [ ] **Step 1: Failing tests:** half-even: 25 × 1/10 → 2, 35 × 1/10 → 4, −25 × 1/10 → −2, 15 × 1/10 → 2, 1 × 1/3 → 0, 2 × 1/3 → 1; `multiply(INT64_MAX, 2/1)` → `ARITHMETIC_OVERFLOW`, `multiply(INT64_MAX, 1/1)` exact, `multiply(INT64_MIN, −1/1)` → `ARITHMETIC_OVERFLOW`, `multiply(INT64_MAX, 3/3)` exact (intermediate exceeds 64 bits); `add` at the limits and mismatched currencies; `negate(INT64_MIN)` → `ARITHMETIC_OVERFLOW`; `allocate(100, {1,1,1})` → 34,33,33; `allocate(−100, {1,1,1})` → −34,−33,−33; `allocate(5, {0,1})` → 0,5; property test (Catch2 `GENERATE(take(200, random(...)))`): random totals/weights always sum to the total and each part differs from the exact share by less than one unit; parse/format round trip for every currency in the catalog; `findCurrency("usd")` → `UNKNOWN_CURRENCY`; every catalog entry's minor units match the list above.
- [ ] **Step 2–5:** run → fail, implement, Process checks, commit.

### Task A4: Identifiers (`base-id`)

**Files:** Create `include/nacar/base/id/{uuid7,id-errors}.hxx`, `src/base/id/uuid7.cc`, `src/base/id/secure-random.hxx`, `src/base/id/secure-random-linux.cc`, `src/base/id/CMakeLists.txt`, tests `tests/unit/base-id-uuid7-test.cc`. Modify `src/base/CMakeLists.txt`, `tests/unit/CMakeLists.txt`.

**Interfaces (Produces):**
- `class Uuid7` with `using Bytes = std::array<std::uint8_t, 16>;`, `static Uuid7 generate(const Clock& clock);`, `static Result<Uuid7> parse(std::string_view text);`, `static Result<Uuid7> fromBytes(const Bytes& bytes);`, `std::string toString() const;` (lowercase `8-4-4-4-12`), `Instant timestamp() const;`, `const Bytes& bytes() const;`, `friend auto operator<=>(const Uuid7&, const Uuid7&) = default;`; private constructor from `Bytes`. `template <> struct std::hash<nacar::Uuid7>`.
- Private: `void fillSecureRandom(std::span<std::uint8_t> bytes);` (Linux `getrandom(2)`, retry on `EINTR`, `std::abort()` on any other failure).
- Errors `nacar::id_errors::{INVALID_UUID ("id.invalid-uuid"), NOT_VERSION_7 ("id.not-version-7")}`.

**Decisions:** Layout per RFC 9562 §5.7 (48-bit big-endian `unix_ts_ms`, version 7, 12-bit `rand_a`, variant `0b10`, 62-bit `rand_b`). Monotonicity per §6.2 Method 1: `rand_a` is a counter; on a new millisecond reseed it randomly with its top bit cleared; within the same millisecond increment; on counter overflow advance the stored timestamp by 1 ms and reseed; if the clock goes backwards keep the last timestamp and increment. State is process-wide and guarded by a mutex. `parse` accepts upper and lower case hex, requires 36 characters with hyphens at 8/13/18/23, and checks version 7 and variant (wrong version → `NOT_VERSION_7`, anything else malformed → `INVALID_UUID`).

- [ ] **Step 1: Failing tests:** RFC 9562 Appendix A.6 vector `017F22E2-79B0-7CC3-98C4-DC0C0C07398F` parses, `timestamp()` = epoch ms 1645557742000, `toString()` is its lowercase form; v4 UUID `f47ac10b-58cc-4372-a567-0e02b2c3d479` → `NOT_VERSION_7`; wrong length/hyphen positions/non-hex/empty → `INVALID_UUID`; with a `ManualClock` frozen, 10 000 generated ids are strictly increasing and all carry the clock's timestamp until the counter overflows, after which the timestamp advances by 1 ms; after `ManualClock` moves backwards the next id is still greater; version/variant bits correct on every generated id; 8 threads × 5 000 ids with `SystemClock` are all unique (run under `tsan`); `std::hash` equal for equal ids; `fromBytes` validates like `parse`.
- [ ] **Step 2–5:** run → fail, implement, Process checks including `tsan`, commit.

### Task A5: Async (`base-async`)

**Files:** Create `include/nacar/base/async/{executor,manual-executor,thread-pool,task,attempt,offload,task-scope,async-errors}.hxx`, `src/base/async/{executor,manual-executor,thread-pool,task-scope}.cc`, `src/base/async/CMakeLists.txt`, `include/nacar/test/run.hxx`, tests `tests/unit/base-async-{task,propagation,affinity,scope,pool}-test.cc`. Modify `src/base/CMakeLists.txt`, `tests/unit/CMakeLists.txt`.

**Interfaces (Produces):**
- `class Executor { public: virtual ~Executor() = default; virtual void post(std::coroutine_handle<> handle) = 0; };` `Executor* currentExecutor();` (the executor running the current thread's handle, or `nullptr`).
- `class ManualExecutor final : public Executor` — thread-safe queue; `void post(...) override; bool runOne(); std::size_t runAll(); bool waitAndRunOne(std::chrono::milliseconds timeout);`
- `class ThreadPool final : public Executor` — `explicit ThreadPool(std::size_t threads);` `std::jthread` workers; the destructor drains the queue, then stops and joins.
- `template <typename T> class [[nodiscard]] Task;` (lazy; move-only; owns its frame; `T` may be `void`).
- `template <typename T> auto attempt(Task<Result<T>> task);` → awaitable whose result is `Result<T>` (no propagation).
- `template <typename Function> Task<std::invoke_result_t<Function>> offload(Executor& executor, Function function);`
- `class TaskScope` — `void spawn(Executor& executor, Task<void> task);` `void requestStop();` `std::stop_token stopToken() const;` `std::size_t active() const;` `Task<void> close();` (requests stop and completes when every spawned task finished); the destructor calls `std::abort()` if `active() != 0`.
- `template <typename T> T nacar::test::run(Task<T> task);` — drives a private `ManualExecutor` until the task completes (waiting for work posted from other threads).
- Errors `nacar::async_errors::CANCELLED ("async.cancelled")`.

**Decisions (the semantics the tests pin):**
- Symmetric transfer between coroutines (no stack growth on long chains of synchronous completions).
- Scheduler affinity: each task records `currentExecutor()` when it first starts. When an awaited task completes on a different executor than the awaiter's, the awaiter is resumed by `post` to its own executor; on the same executor it is resumed by symmetric transfer.
- Error propagation: inside a coroutine returning `Task<Result<U>>`, `co_await` on a `Task<Result<V>>` or on a `Result<V>` yields `V` or completes the coroutine with that error immediately (its frame stays suspended and is destroyed by its owner, so locals' destructors run once). `co_await nacar::attempt(task)` yields the whole `Result`. In a coroutine whose type is not `Task<Result<...>>`, awaiting a `Result`-producing operation without `attempt` is a compile error (`static_assert` with a message naming `nacar::attempt`).
- `Task<Result<void>>`: success is `co_return {};`.
- Cancellation: a task spawned in a `TaskScope` inherits the scope's stop token, and children inherit it from their parent. Every time a coroutine would be resumed after an `co_await` on a nacar task completes, if stop was requested it completes early instead (`Task<Result<U>>` with `CANCELLED`, `Task<void>` simply ends).
- `offload` runs the function on `executor` and resumes the awaiter on the awaiter's own executor. There is no public "switch executor" awaitable.
- References to study: Lewis Baker, "C++ Coroutines: Understanding Symmetric Transfer"; cppcoro `task.hpp`; P3552R3 §"scheduler affinity".

- [ ] **Step 1: Failing tests:** synchronous chains (Task<int>, Task<void>, Task<std::string>, move-only results like `std::unique_ptr<int>`); a chain of 100 000 synchronous awaits does not overflow the stack (symmetric transfer); propagation three levels deep stops at the first error, code after the failing `co_await` never runs (flag), and a RAII counter shows every local destroyed exactly once; `co_await` on a plain `Result` error and success; `attempt` returns the error; affinity: a task run on a `ManualExecutor` awaits `offload(pool, ...)` and after resuming `currentExecutor()` is that `ManualExecutor` and the thread id is the test thread; `offload` result values and `Result` errors; `TaskScope` with 3 tasks waiting on a test awaitable, `close()` completes only after all finish, `requestStop()` makes waiting `Task<Result<int>>` children finish with `CANCELLED` and `Task<void>` children end without running the rest of their body; `TaskScope` destroyed with active tasks aborts (Catch2 cannot test abort: test it via a death-test-free approach — skip this assertion and document it in the report); `ThreadPool` executes 10 000 posted handles across threads and drains on destruction; 1 000 concurrent tasks offloaded to a 4-thread pool all complete (run under `tsan`); everything leak-free under `asan`.
- [ ] **Step 2–5:** run → fail, implement, Process checks including `tsan`, commit.

### Task A6: Logging (`base-log`)

**Files:** Create `include/nacar/base/log/log.hxx`, `src/base/log/log.cc`, `src/base/log/log-config.hxx.in` (configured into the build tree as `<nacar/base/log/log-config.hxx>`), `src/base/log/CMakeLists.txt`, `include/nacar/test/capture-sink.hxx`, `src/base/log/capture-sink.cc`, tests `tests/unit/base-log-test.cc`. Modify `src/base/CMakeLists.txt`, `tests/unit/CMakeLists.txt`, root `CMakeLists.txt` (option `NACAR_LOG_MIN_LEVEL`: `trace|debug|info|warn|error`, default `debug` for Debug builds and `info` otherwise).

**Interfaces (Produces):**
- `enum class Level { trace, debug, info, warn, error };` `struct Record { Level level; Instant at; std::string message; };`
- `class Sink { public: virtual ~Sink() = default; virtual void write(const Record& record) = 0; };` `class StderrSink final : public Sink` (one line per record: `2026-12-14T15:30:00.123Z info message\n`; when `formatInstant` fails the timestamp is written as `@<epochMs>`, e.g. `@-62167219200001 info message\n`, never dropped; written atomically under a mutex with `std::fwrite`).
- `struct LogConfig { Sink& sink; const Clock& clock; Level level; };` `void configure(const LogConfig& config);` (thread-safe; defaults: a process-wide `StderrSink`, `SystemClock`, `Level::info`).
- `template <typename... Args> void trace(fmt::format_string<Args...> format, Args&&... args);` and `debug`, `info`, `warn`, `error` — in `namespace nacar::log`. Each compiles to nothing when its level is below the generated `inline constexpr Level MIN_LEVEL` (`if constexpr`), and formats nothing when below the runtime level.
- `std::string_view levelName(Level level);` (`trace`, `debug`, `info`, `warn`, `error`).
- `nacar::test::CaptureSink final : public Sink` — thread-safe; `std::vector<Record> records() const; void clear();`

**Decisions:** `fmt` formats; no `<iostream>`. A sink or clock passed to `configure` must outlive its use; `configure` swaps both under the same mutex used to read them.

- [ ] **Step 1: Failing tests:** with `CaptureSink` + `ManualClock`, `info("db opened in {} ms", 12)` records level, message `db opened in 12 ms` and the clock's instant; records below the runtime level are not captured and their arguments are not formatted (use an argument type whose `fmt::formatter` counts calls); `levelName` for every level; 8 threads × 1 000 records all captured exactly once; `StderrSink` output line format checked by redirecting the sink into a temporary file (write a test-only `FileSink` in the test file using `std::fwrite` on a `std::tmpfile()`) — or check the formatting function directly if you expose `std::string formatRecord(const Record&)` (do so).
- [ ] **Step 2–5:** run → fail, implement, Process checks including `tsan`, commit.

### Task A7: Validation (`base-validate`)

**Files:** Create `include/nacar/base/validate/{validate,rules,validate-errors}.hxx`, `src/base/validate/rules.cc`, `src/base/validate/CMakeLists.txt`, tests `tests/unit/base-validate-{rules,validate}-test.cc`. Modify `src/base/CMakeLists.txt`, `tests/unit/CMakeLists.txt`.

**Interfaces (Produces):**
- Rules are small value types with `const ErrorDefinition* check(const Value& value) const` (`nullptr` = valid), created by functions: `notEmpty()`, `notBlank()` (not only ASCII whitespace), `minLength(std::size_t)`, `maxLength(std::size_t)`, `length(std::size_t)` (lengths in Unicode code points), `email()`, `range(N min, N max)` (arithmetic, inclusive).
- `template <typename T, typename Member, typename... Rules> constexpr auto field(std::string_view name, Member T::*member, Rules... rules);`
- `template <typename T, typename... Fields> Result<T> validate(T value, Fields... fields);` → the value on success; on failure `Error{.definition = &validate_errors::INVALID_FIELDS, .detail = {}, .fields = {...}}` with one `FieldError{name, rule}` per failing rule, in field order, all fields checked (not first-failure).
- A rule on a `std::optional<V>` member applies to the value only when present.
- Applying a rule to an unsupported type (e.g. `maxLength` on `int`) is a compile error (concept).
- Errors `nacar::validate_errors::{INVALID_FIELDS, EMPTY, BLANK, TOO_SHORT, TOO_LONG, WRONG_LENGTH, INVALID_EMAIL, OUT_OF_RANGE}` with codes `validate.invalid-fields`, `validate.empty`, `validate.blank`, `validate.too-short`, `validate.too-long`, `validate.wrong-length`, `validate.invalid-email`, `validate.out-of-range`.

**Decisions:** Code point counting is private to this module for now (`src/base/validate/`); the auditor will switch it to `nacar::countCodePoints` from `base-text` when both are merged. `email()`: exactly one `@`, local part 1–64 bytes, domain with at least one `.` and labels 1–63 of `[A-Za-z0-9-]` not starting or ending with `-`, no whitespace, total ≤ 254 bytes. Members may be `std::string`, `std::string_view`, arithmetic types or `std::optional` of those.

- [ ] **Step 1: Failing tests:** each rule's pass/fail boundaries (`maxLength(3)` accepts `"añ€"` — 3 code points, 6 bytes — and rejects `"abcd"`); `notBlank` rejects `" \t\n"`; email accepts `a@b.co`, `first.last+tag@sub.example.org`, rejects `a@b`, `@b.co`, `a@@b.co`, `a b@c.co`, `a@-b.co`, a 65-byte local part; `range(1, 10)` boundaries; `validate` of a struct with three fields where two fail reports both in order with the right rules; optional absent passes, present-and-invalid fails; success returns the (moved) value unchanged.
- [ ] **Step 2–5:** run → fail, implement, Process checks, commit.

### Task A8: Gates (`tools/gates`)

**Files:** Create `tools/CMakeLists.txt`, `tools/gates/CMakeLists.txt`, `tools/gates/main.cc`, `tools/gates/{source-scanner,comments-gate,banned-gate,layout-gate}.{hxx,cc}`, fixtures `tests/gates/<gate>/{pass,fail}/...`, `tests/gates/CMakeLists.txt`, `cmake/nacar-check-format.cmake`. Modify root `CMakeLists.txt` (`add_subdirectory(tools)`), `tests/CMakeLists.txt`.

**Interfaces (Produces):**
- Executable `nacar-gate <comments|banned|layout> <root>` — prints `path:line: message` per violation, exit 0 when clean, 1 on violations, 2 on usage errors. Uses `std::filesystem`; built with the same strict flags (no exceptions: use the `std::error_code` overloads).
- `source-scanner`: a C++ lexer that returns, for a file, the code with comments and the contents of string/char literals (including raw strings `R"delim(...)delim"`, escapes, digit separators `1'000`) removed, keeping line numbers, plus the list of comments found with their lines.
- `comments`: any comment in `.c/.cc/.h/.hxx` and any `#` comment in `CMakeLists.txt`/`*.cmake` is a violation.
- `banned`: the Global Constraints banned list, applied to code with literals and comments stripped, on whole tokens. Exceptions: Catch2 macros under `tests/` (`throw`/`try`/`catch` stay banned everywhere); `system_clock::now` only in `src/base/time/system-clock.cc`; preprocessor lines `#pragma once` and `#include` everywhere; `#if`/`#ifdef`/`#ifndef`/`#define`/`#endif`/`#else`/`#elif` only in `include/nacar/nacar.h` or when the macro name starts with `NACAR_`; C files (`.c`) skip the `typedef`/C-array/C-cast rules.
- `layout`: C/C++ files only under `include/`, `src/`, `tests/`, `tools/`, `plugins/`, `hosts/`, `examples/`; file names kebab-case (`^[a-z0-9]+(-[a-z0-9]+)*\.(hxx|cc|h|c)$`, plus `.hxx.in`); unit tests named `tests/unit/[a-z0-9-]+-test.cc`; `.md` only under `docs/` or the root files `README.md`, `RULES.md`, `CONTEXT.md`; no directories named `scripts`, `utils`, `util`, `common`, `helpers`, `misc`; every `.hxx` and `.h` starts with `#pragma once` (except `include/nacar/nacar.h`, which may use an include guard).
- When scanning the repository root, `build/`, `.git/` and `tests/gates/` are skipped.
- ctest entries: `gate-<g>-tree` (repository root must pass; the tree walk skips `.git/`, `build/` and the fixture root `tests/gates/`, whose fail fixtures violate rules on purpose), `gate-<g>-pass` (fixture pass dir), `gate-<g>-fail` (fixture fail dir, `WILL_FAIL`), one fail fixture per rule; `format` (clang-format `--dry-run -Werror` on every C/C++ file of the tree, via `cmake -P cmake/nacar-check-format.cmake`); custom target `tidy` running `run-clang-tidy -p <build dir> -quiet` over `src/` and `tools/` and `tests/unit/`.

- [ ] **Step 1: Failing tests:** unit tests for the scanner in `tests/unit/tools-source-scanner-test.cc` (comment inside a string is not a comment, `"//"` and `R"(/* x */)"` and `'/'` are code, `// x` at end of line and multi-line `/* */` are reported with correct lines, `1'000` is not a char literal); the fixture dirs; the tree run.
- [ ] **Step 2–5:** run → fail, implement, Process checks, commit. The tree gates must pass on the code that exists on main.

### Task A9: C ABI slice and Rust check (`capi`)

**Files:** Create `include/nacar/nacar.h`, `include/nacar/nacar.hxx`, `src/capi/{app,version}.cc`, `src/capi/CMakeLists.txt`, `src/capi/.clang-tidy`, `abi/nacar.symbols`, `cmake/nacar-check-abi.cmake`, tests `tests/unit/capi-app-test.cc`, `tests/abi/abi-c-test.c`, `tests/abi/rust/{Cargo.toml,build.rs,src/main.rs}`, `tests/abi/CMakeLists.txt`, `docs/decisions/0002-c-abi-naming.md`. Modify `src/CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/unit/CMakeLists.txt`.

**Interfaces (Produces):**
- C (no `typedef`, everything `struct nacar_*`, C11 and C++ compatible, `extern "C"` guard): `struct nacar_str { const char* data; size_t size; };` `struct nacar_result { int32_t ok; struct nacar_str error_code; struct nacar_str error_message; };` (strings with static lifetime) `struct nacar_version { uint32_t major; uint32_t minor; uint32_t patch; };` `struct nacar_app_desc { uint32_t struct_size; struct nacar_str id; };` opaque `struct nacar_app;`
- `NACAR_API struct nacar_version nacar_version_get(void);` `NACAR_API struct nacar_result nacar_app_create(const struct nacar_app_desc* desc, struct nacar_app** out_app);` `NACAR_API void nacar_app_destroy(struct nacar_app* app);` (null is a no-op) `NACAR_API struct nacar_str nacar_app_id(const struct nacar_app* app);`
- Errors (C++ catalog `nacar::abi_errors`): `NULL_ARGUMENT` (`abi.null-argument`), `STRUCT_TOO_SMALL` (`abi.struct-too-small`), `INVALID_APP_ID` (`abi.invalid-app-id`: empty, or not reverse-DNS `^[a-z][a-z0-9]*(\.[a-z][a-z0-9-]*)+$`, or invalid UTF-8).
- C++ wrapper `nacar.hxx` (header-only, only calls `nacar.h`): `struct AppDesc { std::string_view id; };` `class App` move-only RAII with `static Result<App> create(const AppDesc& desc);` and `std::string_view id() const;`; `Version version();`
- Shared library target `nacar::runtime` (output `libnacar.so`; renamed to `nacar_capi` and `nacar::capi` on 2026-12-15, owner decision, see ADR 0015), hidden visibility, only `NACAR_API` symbols exported, version from `project()`.

**Decisions:** `NACAR_API` expands to `__attribute__((visibility("default")))` on GCC/Clang and `__declspec(dllexport/dllimport)` on Windows (selected by `NACAR_BUILDING_RUNTIME`, renamed `NACAR_BUILDING_CAPI` on 2026-12-15). `struct nacar_app` is defined in `src/capi/app.cc` holding the C++ state, so no `reinterpret_cast` is needed. `src/capi/.clang-tidy` inherits the root config and switches function, struct, parameter and variable naming to `lower_case` for the C ABI entry points (explain in ADR 0002). `abi/nacar.symbols` is the sorted list of exported symbols; ctest `abi-symbols` fails if `nm -D --defined-only` of `libnacar.so` differs. ctest `abi-c` builds and runs the C test (C11, `-Wall -Wextra -Werror -pedantic`). ctest `abi-rust` runs `cargo run --release` in `tests/abi/rust` with `CARGO_TARGET_DIR` inside the build dir, `bindgen` as a build-dependency over `nacar.h`, linking `libnacar`; the Rust program asserts the version equals the CMake project version, creates an app with id `dev.nacar.hello`, reads it back, destroys it, and checks that an empty id returns `abi.invalid-app-id`.

- [ ] **Step 1: Failing tests:** C++ unit tests through `nacar.hxx` and through the raw C functions: valid id round trip; null desc/out → `abi.null-argument`; `struct_size` smaller than the struct → `abi.struct-too-small`; invalid ids (`""`, `"Dev.x"`, `"dev"`, `"dev..x"`, `"dev.x "`, invalid UTF-8) → `abi.invalid-app-id`; `nacar_app_destroy(nullptr)` safe; moved-from `App` destroys nothing.
- [ ] **Step 2–5:** run → fail, implement, Process checks plus `ctest -R abi-`, commit.

---

## Auditor validation (per task, before merge)

1. Read every line of the diff against this plan and RULES.md.
2. Rebuild from scratch in an audit worktree: `debug`, `clang-debug`, `release`, `asan`, `tsan`, `coverage` (report line/branch coverage of the task's files; investigate anything under 95% lines).
3. clang-tidy with zero diagnostics, clang-format clean, gates (once A8 is merged).
4. Write adversarial tests the implementer did not write (boundaries, malformed input, concurrency, lifetimes) and run them.
5. Mutation spot-checks: break a branch in the implementation and confirm a test fails.
6. Merge with `--no-ff` only when everything is green; integrate shared CMake lists by hand.
