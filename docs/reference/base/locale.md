# nacar::base locale plural rules

Module `base-locale`: `include/nacar/base/locale/{plural,locale-errors}.hxx` and
`src/base/locale/`. The rules come from CLDR release 49, pinned in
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
