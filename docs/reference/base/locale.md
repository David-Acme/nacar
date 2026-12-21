# nacar::base locale

Module `base-locale`: `include/nacar/base/locale/{plural,locale,locale-errors}.hxx` and
`src/base/locale/`. This page covers the plural rules and the formatter port (`LocaleFormatter`). The rules come from CLDR release 49, pinned in
`src/base/locale/plurals/pin.cmake`, and are compiled into a binary table at build
time by `tools/plurals` (`nacar-plurals`).

## Categories

`enum class PluralCategory : std::uint8_t` has the values `zero`, `one`, `two`,
`few`, `many` and `other`. Every lookup returns one of them.

## Operands

`PluralOperands` is the input to a lookup. It holds the digits of the number,
not the number itself:

| Field | Operand | Meaning | `1.50` |
|---|---|---|---|
| `integer` | `i` (and `n`) | integer digits, no leading zeros, absolute value | `1` |
| `fraction` | `f`, `t`, `v`, `w` | visible fraction digits, trailing zeros kept | `50` |
| `exponent` | `c`, `e` | exponent of compact notation, `0` when absent | `0` |

The CLDR operands derived from these fields are:

| Operand | Value for `1.50` |
|---|---|
| `n` | absolute value, 1.5 |
| `i` | integer digits, 1 |
| `v` | number of visible fraction digits, 2 |
| `w` | visible fraction digits without trailing zeros, 1 |
| `f` | visible fraction digits as an integer, 50 |
| `t` | fraction digits without trailing zeros as an integer, 5 |
| `c`, `e` | exponent, 0 |

The visible digits matter. `1` and `1.0` are different operands: `v` is 0 for
the first and 1 for the second, so English gives `one` for `1` and `other` for
`1.0`.

### From an integer

`pluralOperands(value)` takes any integral type except `bool`. The sign is
dropped, because CLDR uses the absolute value, so `-1` has the operands of `1`.
An integer has `v = 0`.

### From a decimal string

`parsePluralOperands(text)` accepts:

- an optional `+` or `-`,
- one or more digits, leading zeros allowed,
- optionally `.` followed by fraction digits, which are kept as written,
- optionally `c` or `e` followed by an exponent of at most 18.

Anything else returns `locale.invalid-operand`, including underscores, spaces,
thousands separators and a second decimal point.

### Compact notation

For `M c E` (or `M e E`) the decimal point moves `E` places to the right, as in
UTS #35. The integer and fraction operands are computed after the move:

| Input | `integer` | `fraction` | `exponent` | `v` |
|---|---|---|---|---|
| `1c6` | `1000000` | (empty) | 6 | 0 |
| `1.2c3` | `1200` | (empty) | 3 | 0 |
| `1.2005c3` | `1200` | `5` | 3 | 1 |

The exponent is kept as written, so `1.2005c3` has `e = 3`.

## Cardinal and ordinal lookup

```
Result<PluralCategory> cardinalCategory(std::string_view locale, const PluralOperands& operands);
Result<PluralCategory> ordinalCategory(std::string_view locale, const PluralOperands& operands);
```

The lookup reads the rule set for the locale and returns the first category whose
condition holds, in the order `zero`, `one`, `two`, `few`, `many`, `other`.
When no condition holds, the result is `other`.

The operands are checked before the lookup, because a `PluralOperands` can also be
built by hand without `parsePluralOperands`. The lookup fails with
`locale.invalid-operand` unless `integer` is a non-empty string of digits,
`fraction` is a string of digits (it may be empty), and `exponent` is at most 18.
Leading zeros in `integer` are accepted. The locale is checked first, so a bad
locale fails with `locale.invalid-identifier` even when the operands are also bad.

### Locale identifiers

The locale is a BCP 47 language tag with an optional script and region:

- `language` is 2 to 8 letters,
- `script` is 4 letters,
- `region` is 2 letters or 3 digits.

Subtags are separated by `-` or `_`. The comparison ignores case, so `pt_pt`,
`pt-PT` and `PT-pt` name the same locale. Tags with variants or extensions are
rejected with `locale.invalid-identifier`, for example `ca-ES-valencia`,
`en-US-POSIX` and `de-u-co-phonebk`.

Underscores are accepted as separators, so `sr_Latn_RS` is the same as `sr-Latn-RS`.

### Fallback

If the locale is not in the table, the lookup drops the last subtag and tries
again. For `sr-Latn-RS` the order is `sr-Latn-RS`, `sr-Latn`, `sr`. When nothing
matches, the rules are those of the root locale, which has no conditions, so every
number is `other`.

Two locales with the same rules share one rule set in the table.

## Rule language

The generator reads each `pluralRule` of CLDR's `plurals.xml` and `ordinals.xml`.
The conditions use these forms:

- relations `=` and `!=` with `n`, `i`, `f`, `t`, `v`, `w`, `c` or `e`,
- `%` (modulus) on any operand, for example `i % 1000000`,
- ranges `a..b` and lists `a, b, c`,
- `and` and `or`, where `and` binds tighter than `or`.

Other syntax is a generator error (`plural-pack.invalid-rule`).

A relation holds only when its value is an integer that lies in the range (after
`%`, the value keeps its fraction, so `1.5 % 1` is `0.5`, which is not an integer
and matches no `=` relation). `!=` is the negation of the same test, so `n != 1`
holds for `1.5`. For example `n = 0..1` does not match `0.5`, which is why CLDR
writes `i = 0..1` when a decimal below 2 should count as `one`.

## Errors

| Code | When |
|---|---|
| `locale.invalid-identifier` | the locale is not a language with an optional script and region |
| `locale.invalid-operand` | `parsePluralOperands` rejects the text, or a lookup gets operands that are not digits or have an exponent above 18 |
| `locale.invalid-table` | the embedded table is corrupt (bad magic, version, offsets or counts) |

The generator reports `plural-pack.malformed-xml`, `plural-pack.missing-plurals`,
`plural-pack.key-too-long`, `plural-pack.duplicate-locale`,
`plural-pack.invalid-category`, `plural-pack.invalid-rule` and
`plural-pack.limit-exceeded`.

## Table format

`plurals.bin` is a little-endian file:

- a header of the 4-byte magic `NPLR`, a `u32` version (1) and a `u32` entry count,
- one 20-byte entry per locale, sorted by key: a 12-byte NUL-padded locale key,
  then the `u32` offsets of its cardinal and ordinal rule sets,
- the rule sets, shared when identical.

A rule set is a list of rules. A rule is a category and a list of groups that are
ORed. A group is a list of relations that are ANDed. A relation names an operand,
a `negated` flag, a modulus (0 for none) and a list of ranges. The runtime checks
every offset and count before it reads a field.

The table is embedded into the library as `nacar::locale_detail::bundledPlurals()`
from the committed `plurals.bin`. The build fails if `plurals.xml` or
`ordinals.xml` does not match the SHA-256 pins in `pin.cmake`.

## Updating CLDR

`cmake --build <build-dir> --target nacar-plurals-update` downloads both files from
the URLs in `pin.cmake` with TLS verification, checks their SHA-256 pins, runs
`nacar-plurals` to write `plurals.bin`, and copies the two XML files into the source
tree. To move to a new release, change the version, URLs and SHA-256 values in
`pin.cmake`, run the update target, and commit the three files together.

## Formatter port

`nacar/base/locale/locale.hxx` declares the port that formats user-facing text. The public
header has no ICU, CoreFoundation or JNI type. `tr()` takes its formatting from this port only,
never from a backend. The design is [ADR 0007](../../decisions/0007-locale-ports-per-platform.md).

| Type or function | Purpose |
|---|---|
| `Locale` | A canonical BCP 47 tag from `parseLocale`, such as `sr-Latn-RS`. Extensions and variants are rejected. |
| `DecimalValue` | An exact decimal: `mantissa` times 10^-`scale`, scale 0 to 18. |
| `DateTimeRequest` | A calendar date, a wall-clock time and a skeleton. |
| `InstantRequest` | An `Instant`, the `TimeZone` to show it in, and a skeleton. |
| `NumberRequest` | A `DecimalValue` with minimum and maximum fraction digits and a grouping flag. |
| `MoneyRequest` | A `Money` amount. Its digits come from `findCurrency`. |
| `ListRequest` | Items and a `ListStyle`: `conjunction`, `disjunction` or `unit`. |
| `LocaleFormatter` | `formatDateTime`, `formatInstant`, `formatNumber`, `formatPercent`, `formatMoney`, `formatList`, and `backendName()`. |
| `openSystemLocaleFormatter()` | The platform formatter, or `BACKEND_UNAVAILABLE`. |
| `openInvariantLocaleFormatter()` | The deterministic formatter that is always available. |

### Skeletons

A skeleton is a non-empty string of ASCII letters, such as `yMMMd` or `Hm`, as in ICU's
skeleton syntax. A skeleton that contains a letter for seconds or fractions (`s`, `S`, `A`) or a
zone (`z`, `Z`, `v`, `V`, `O`, `X`, `x`) fails with `locale.unsupported-skeleton`. Other characters
also fail with that code.

A `DateTimeRequest` must be a real date from year 0000 to 9999, with an hour below 24. Otherwise it
fails with `locale.invalid-calendar-value`.

### Instants

`formatInstant` converts the instant with the caller's `TimeZone` (ADR 0005). It then formats the
wall-clock fields through the same path as `formatDateTime`, in UTC. ICU never does zone
arithmetic. A local date outside years 0000 to 9999 fails with `locale.invalid-calendar-value`.

### Numbers, percent and money

- Rounding is half-even. The system backend requests it explicitly (`UNUM_ROUND_HALFEVEN`).
- `formatMoney` looks the currency up in `nacar/base/money/currency.hxx`. An unknown code fails with
  `money.unknown-currency`. The fraction digits are always the table's `minorUnits`, whatever
  the caller put in `Currency`.
- `formatPercent` multiplies the value by 100 and adds `%`.
- The system backend formats exact decimals through `unum_formatDecimal`, so every digit of the
  mantissa survives. A value with more digits than a double holds is exact on Linux and Windows.

### Backends

| Platform | File | Backend |
|---|---|---|
| Linux | `src/base/locale/locale-linux.cc` | ICU loaded with `dlopen`. |
| Windows | `src/base/locale/locale-windows.cc` | `icu.dll` loaded from System32 with `LoadLibraryExW`. |
| Android | `src/base/locale/locale-android.cc` | Not implemented: `BACKEND_UNAVAILABLE`. |
| Apple | `src/base/locale/locale-apple.cc` | Not implemented: `BACKEND_UNAVAILABLE`. |
| Every platform | `src/base/locale/locale-invariant.cc` | Invariant, used only when the caller asks for it. |

The shared ICU code is in `src/base/locale/locale-icu.cc`. It binds the functions it uses by
name, with no link-time dependency on ICU. ICU is loaded from the system and not shipped, so it has
no licence record (see the licenses gate reference, "System libraries").

Android has no system backend at any API level. `openSystemLocaleFormatter` (`locale.cc`) calls
`openPlatformBackend`, which in `locale-android.cc` returns `BACKEND_UNAVAILABLE` without loading
anything: no `dlopen` and no JNI call. API 29 and 30 therefore behave as API 35 does. The call
returns an error, and there is no implicit fallback: the caller opens `openInvariantLocaleFormatter()`
itself. The NDK ships `libicu.so` only from API 31 (its sysroot has stubs for levels 31 to 37), and its
headers do not declare `udat`, `unum`, `ulistformatter`, `udatpg`, `ucal` or `ucurr`. A future Android
backend that uses the NDK library must check the API level first.

- **Linux.** The loader opens `libicuuc.so.N` and `libicui18n.so.N` for N from 99 down to 58, then
  tries the unversioned `libicuuc.so` and `libicui18n.so`. A pair is accepted when `u_getVersion_N`
  resolves. Every other symbol is then resolved with the suffix `_N`. The libraries are opened with
  `RTLD_NODELETE`, so ICU stays loaded for the life of the process and its caches are not stranded.
- **Windows.** `icu.dll` is loaded with `LoadLibraryExW(L"icu.dll", nullptr,
  LOAD_LIBRARY_SEARCH_SYSTEM32)`. The functions use their plain names, as the MSVC STL does.
  The `SystemLibraryNames` argument is ignored on Windows.
- **Invariant.** ISO dates (`2026-12-15`, `2026-12-15 09:05`), ASCII digits, `,` as the thousands
  separator and `.` as the decimal point. The money form is `PEN 1,234.50`, percent is `25.34%`, and
  lists use the English words `and` and `or`. The output does not depend on the locale. A value
  with more fraction digits than requested fails with `locale.unrounded-value` (the invariant
  backend never rounds).

### Fallback

`openSystemLocaleFormatter()` returns `locale.backend-unavailable` when no system library can be
loaded. Nothing falls back silently. The caller opens `openInvariantLocaleFormatter()` explicitly
if it accepts the invariant output.

A well-formed tag whose language ICU has no data for (`xx-ZZ`, `und`) is opened as the ICU root
locale. The ICU backend reads the languages ICU has data for once, when it loads
(`uloc_countAvailable` and `uloc_getAvailable`), and compares the tag's language subtag against
them, ignoring case. Left to itself, ICU would open the process default locale instead, which
depends on the environment: under `LANG=C` that is `en_US_POSIX`, which writes `1234` where the root
locale writes `1,234`. A language ICU knows keeps the full tag, and ICU's own fallback then goes up
the CLDR parent chain (`es_PE` to `es` to root).

### Threads and caching

A `LocaleFormatter` is movable and not copyable. It is not thread-safe: each thread owns its
formatter. Two formatters share no state, and the ICU library is read-only once loaded.

Each formatter caches the ICU objects it opens: date formats per locale and skeleton, number
formats per locale, style, digit counts, grouping and currency, and list formatters per locale and
style. Opening an ICU format costs about 170 microseconds for the pattern generator and 17
microseconds for `udat_open`, and formatting costs about 1 microsecond (see the S8 spike). When a
cache reaches 64 entries it is emptied, so a long run with many locales does not grow without bound.

### Test strategy across ICU versions

The exact text that ICU prints changes with its version. For example, the space before the
percent sign in `es-PE` is `25%` under ICU 78.3 and `25 %` under ICU 72.1. The system-backend
tests therefore check properties, not text:

| Property | Test in `base-locale-system-test.cc` |
|---|---|
| The backend name is `icu <major>.<minor>` | `the system formatter names its ICU version` |
| The English month name and the wall clock of the zone | `the system formatter writes an English date with a month name`, `an instant shows the wall clock of its zone, not a shifted one` |
| `hi-IN` Indian grouping `12,34,567` | `hi-IN groups thousands in the Indian style` |
| `ar-EG` digits from U+0660 to U+0669, no ASCII digit | `ar-EG writes Arabic-Indic digits` |
| `de-DE` comma decimal separator | `de-DE uses a comma as the decimal separator` |
| Currency digits from nacar's table | `money uses the table's minor units with the locale's separators` |
| Half-even ties | `half-even rounding breaks ties to the even digit` |
| Exact long decimals | `exact decimals keep every digit beyond the precision of a double` |
| List order and conjunction for `en` and `es` | `lists keep the item order and the English conjunction`, `lists keep the item order and the Spanish conjunction` |

Exact text is tested only on the invariant backend, which is deterministic: `base-locale-invariant-test.cc`.
The tests that do not depend on the system library are in `base-locale-request-test.cc`: tags,
skeletons, calendar values, digit limits and instants.

The system tests run on Linux and Windows only. The loader test `base-locale-loader-test.cc` runs on
Linux, and `base-locale-unavailable-test.cc` runs on Android, Apple and any other platform that has
no system backend.

When the system library cannot be loaded, the system-test executable exits with the ctest skip
code 77 (`SKIP_RETURN_CODE 77`), so the run shows each test as skipped and never as passed.
Setting `NACAR_REQUIRE_SYSTEM_LOCALE=1` turns that skip into a failure. CI sets it on the jobs that
have a system backend and run the system test:

- the Linux jobs in `ci.yml`: the distribution containers, the sanitizer jobs and the coverage job;
- the MinGW job under Wine and the Windows MSVC and clang-cl jobs in `platforms.yml`.

It is not set on the Android, Apple and iOS jobs, because those platforms have no system backend yet,
or on the fuzz job, which does not read it.

The Wine job runs the Windows backend against Wine 11.23's `icu.dll`, which is ICU 72.1 with tzdata
2022g.

