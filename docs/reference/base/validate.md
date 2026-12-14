# nacar::base validation

Module `base-validate`: `include/nacar/base/validate/{rules,validate,validate-errors}.hxx`
and `src/base/validate/rules.cc`.

## Rules

A rule is a value created by a function. Its `check(value)` returns `nullptr`
when the value passes, or the rule's `ErrorDefinition` when it fails.

| Factory | Applies to | Passes when | Error |
|---|---|---|---|
| `notEmpty()` | string | at least one byte | `validate.empty` |
| `notBlank()` | string | at least one code point that is not White_Space | `validate.blank` |
| `minLength(n)` | string | at least `n` code points | `validate.too-short` |
| `maxLength(n)` | string | at most `n` code points | `validate.too-long` |
| `length(n)` | string | exactly `n` code points | `validate.wrong-length` |
| `email()` | string | valid e-mail address, see below | `validate.invalid-email` |
| `range(min, max)` | integer or floating point except `bool` | `min <= value <= max` | `validate.out-of-range` |

`notBlank`, `minLength`, `maxLength` and `length` report `validate.invalid-text`
when the string is not well-formed UTF-8, before they test their own condition.
`notEmpty` checks only the byte count, so it accepts any non-empty string.
`email` reports `validate.invalid-email` for any byte outside ASCII.

Strings are `std::string` or `std::string_view`. The bounds of `range` and the
member type must be the same type: `range(1, 10)` applies to `int`, not to
`long` or `double`.

### Code points

Lengths count Unicode code points. Text must be well-formed UTF-8 (Unicode
Standard, Table 3-7: no overlongs, no surrogates, nothing above U+10FFFF, no
truncated sequences, no stray continuation bytes). Each well-formed sequence
counts as one code point. Text that is not well-formed is never counted:
`notBlank`, `minLength`, `maxLength` and `length` return
`validate.invalid-text`. Examples of text that gets this error:

- `E2 82` (truncated sequence)
- `C0 80` (overlong NUL)
- `ED A0 80` (surrogate U+D800)
- `F4 90 80 80` (above U+10FFFF)
- `80` (continuation byte with no lead byte)

`añ€` is well-formed: 3 code points and 6 bytes.

### notBlank

`notBlank` fails when every code point is White_Space, including the empty
string. Text that is not well-formed UTF-8 fails with `validate.invalid-text`
instead. The set is the Unicode `White_Space` property of
[PropList.txt](https://www.unicode.org/Public/UCD/latest/ucd/PropList.txt)
(Unicode 18.0.0):

| Code points | Names |
|---|---|
| U+0009..U+000D | tab, line feed, vertical tab, form feed, carriage return |
| U+0020 | space |
| U+0085 | next line |
| U+00A0 | no-break space |
| U+1680 | ogham space mark |
| U+2000..U+200A | en quad .. hair space (includes U+2007 figure space) |
| U+2028 | line separator |
| U+2029 | paragraph separator |
| U+202F | narrow no-break space |
| U+205F | medium mathematical space |
| U+3000 | ideographic space |

Not White_Space, so they make a string non-blank: U+001C..U+001F, U+180E,
U+200B, U+2060, U+FEFF.

### E-mail

`email()` accepts an ASCII address that follows the character set and domain
rules of the
[valid e-mail address definition in the WHATWG HTML Standard](https://html.spec.whatwg.org/multipage/input.html#valid-e-mail-address),
with a stricter local part and the limits below:

- local part: a Dot-string as defined by RFC 5321, section 4.1.2,
  `Dot-string = Atom *("." Atom)` with `Atom = 1*atext`, where `atext` is
  the set from RFC 5322. The local part is one or more atoms separated by
  single dots, so a leading dot, a trailing dot or `..` is rejected. Quoted
  local parts are not supported.
- `@`, exactly one
- domain: labels of `A-Z a-z 0-9 -` separated by `.`, each label 1 to 63
  characters, starting and ending with a letter or digit

The WHATWG local part accepts `.a@b.co`, `a.@b.co` and `a..b@c.co`. This rule
rejects them, because RFC 5321 does not allow them.

Beyond the WHATWG definition, `email()` also requires:

- the domain has at least one `.`, so `a@localhost` is rejected;
- the local part is at most 64 octets (RFC 5321, section 4.5.3.1.1);
- the whole address is at most 254 octets. RFC 5321, section 4.5.3.1.3,
  limits a path to 256 octets including its two angle brackets.

### range

Bounds are inclusive. A NaN value is rejected. A minimum above the maximum,
or a NaN bound, rejects every value. `bool` is not supported.

## Validating a value

```cpp
const auto result = nacar::validate(
    Form{.name = "Ana", .email = "ana@example.org", .age = 30},
    nacar::field("name", &Form::name, nacar::notEmpty(), nacar::maxLength(40)),
    nacar::field("email", &Form::email, nacar::email()),
    nacar::field("age", &Form::age, nacar::range(0, 120)));
```

- `validate` returns `Result<T>`. On success it holds the value, moved in.
- On failure the error is `validate.invalid-fields` with an empty `detail`
  and one `FieldError` per failing rule. Fields appear in declaration order,
  and rules of one field appear in rule order. Every field and every rule is
  checked, so one result lists all failures.
- `field` takes the name as given, copies it into each error, and never
  interprets it. Names such as `lines[2].amount` are valid.
- A member of type `std::optional<V>` is checked with the rule for `V` only
  when it has a value. An absent value passes.
- A field accepts only rules that its member type supports, and `validate`
  accepts only fields declared for its own value type. Both are compile
  errors otherwise.
- A field with no rules never fails.
