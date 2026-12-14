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

Strings are `std::string` or `std::string_view`. The bounds of `range` and the
member type must be the same type: `range(1, 10)` applies to `int`, not to
`long` or `double`.

### Code points

Lengths count Unicode code points. A well-formed UTF-8 sequence (Unicode
Standard, Table 3-7: no overlongs, no surrogates, nothing above U+10FFFF,
no truncated sequences) counts as one code point. Every byte that does not
start a well-formed sequence counts as one code point. Examples:

- `añ€` is 3 code points and 6 bytes.
- `E2 82` (truncated) is 2 code points.
- `E2 82 41` is 3 code points: `E2` and `82` are invalid bytes, `41` is `A`.
- `C0 80` (overlong NUL) is 2 code points.

No rule rejects invalid UTF-8 as such, because the error catalog has no code
for it. Invalid bytes are never White_Space, so `notBlank` accepts them, and
`email` rejects them because its check is ASCII-only.

### notBlank

`notBlank` fails when every code point is White_Space, including the empty
string. The set is the Unicode `White_Space` property of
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

`email()` accepts the definition of a
[valid e-mail address in the WHATWG HTML Standard](https://html.spec.whatwg.org/multipage/input.html#valid-e-mail-address),
which is an ASCII subset of RFC 5322 with a simplified domain:

- local part: one or more of `A-Z a-z 0-9 . ! # $ % & ' * + / = ? ^ _ ` { | } ~ -`
- `@`, exactly one
- domain: labels of `A-Z a-z 0-9 -` separated by `.`, each label 1 to 63
  characters, starting and ending with a letter or digit

Following the cited definition, `.a@b.co`, `a..b@c.co` and `..@b.co` are
accepted.

Three limits are added on top of the WHATWG definition:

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
