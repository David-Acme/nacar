# nacar::base JSON

Module `base-json`: `include/nacar/base/json/{json,json-errors,writer,convert}.hxx`
and `src/base/json/{parse,value,writer}.cc`. It is the only JSON parser in the
project. It wraps [yyjson](https://github.com/ibireme/yyjson) 0.12.0 (MIT),
taken from Conan Center. No yyjson type appears in a public header.

## Parsing

`parse(text)` returns `Result<Document>`. The input is a `std::string_view`;
the parser copies it, so the text need not outlive the call.

The parser follows RFC 8259:

- one value of any kind at the top level; whitespace is space, tab, line feed
  and carriage return only;
- no comments, no trailing commas, no `NaN`, `Infinity` or `-Infinity`, no
  leading `+`, no leading zeros, no single quotes, no unquoted keys;
- no byte order mark (`EF BB BF`);
- strings: no unescaped control character below U+0020; an escape that is not
  defined by RFC 8259 is an error; a lone surrogate escape such as `\uD800` or
  `\uDC00` is an error, and a valid pair such as `𝄞` is accepted;
- the whole input is well-formed UTF-8, checked before parsing, so overlong
  forms, surrogates encoded as UTF-8 and bytes above U+10FFFF are errors.

Duplicate member names are kept in document order. `member()` returns the
first one.

Numbers keep their text as written. An integer literal has no fraction and no
exponent; any other number literal is a number. `parse` accepts any number the
grammar allows, however large. The value is checked when it is read: see
`integer()` and `number()` below.

### Limits

| Name | Value | Limit |
|---|---|---|
| `json::MAX_DEPTH` | 128 | Nesting of arrays and objects. Scalars do not count. `[[…]]` with 128 levels parses; 129 levels fail with `json.too-deep`. |
| `json::MAX_INPUT_BYTES` | 16 MiB (16 × 1024 × 1024) | Input size in bytes. A larger input fails with `json.too-large`, before parsing. |

### Parse errors

- `json.invalid-json`: the text breaks the rules above. The `detail` has
  yyjson's message and the byte offset, for logs only.
- `json.too-large`, `json.too-deep`, `json.invalid-utf8`: the limits above.

## Values

A `Document` owns the parsed text. A `Value` is a view into it, valid while
the `Document` lives. `Document` is move-only. Values are read-only.

| Method | Returns | Errors |
|---|---|---|
| `kind()` | `Kind`: `null`, `boolean`, `integer`, `number`, `string`, `array`, `object` | none |
| `boolean()` | `bool` | `json.wrong-kind` |
| `integer()` | `std::int64_t`, exact | `json.wrong-kind` for a number literal with a fraction or exponent; `json.integer-out-of-range` for an integer literal outside int64, such as `9223372036854775808` or `-9223372036854775809` |
| `number()` | `double`, nearest value (ties to even) | `json.wrong-kind` for a non-number; `json.number-out-of-range` when the conversion overflows (`1e400`) or underflows (`1e-400`) |
| `string()` | `std::string_view`, the decoded text | `json.wrong-kind` |
| `elements()` | `std::vector<Value>` in order | `json.wrong-kind` |
| `member(name)` | `Value` of the first member named `name` | `json.wrong-kind` for a non-object; `json.missing-field` when absent |
| `contains(name)` | `bool` | none; `false` for a non-object |

`integer()` never truncates: a literal that does not fit int64 is an error.
`number()` accepts integer literals and rounds them, so `9007199254740993`
reads as the double 9007199254740992. Use `integer()` when the exact value matters.

## Writing

`Writer` builds compact UTF-8 JSON in call order. Member order is the order
of the `key()` calls. `finish()` returns `Result<std::string>`.

```cpp
auto writer = nacar::json::Writer{};
writer.beginObject();
writer.key("name");
writer.string("nacar");
writer.key("items");
writer.beginArray();
writer.integer(1);
writer.number(2.5);
writer.endArray();
writer.endObject();
const auto text = writer.finish();
```

- `null()`, `boolean(bool)`, `integer(std::int64_t)`, `number(double)`,
  `string(std::string_view)`, `beginArray()`, `endArray()`, `beginObject()`,
  `key(std::string_view)`, `endObject()`.
- `value(const Value&)` copies a parsed value. Numbers are copied as written, so
  `1E2` stays `1E2` and `9223372036854775808` stays exact.
- `reject(Error)` records an error from the caller, for example a value that
  the caller cannot format.

Strings are escaped as follows: `"` and `\` get a backslash; U+0008, U+000C,
U+000A, U+000D and U+0009 get `\b`, `\f`, `\n`, `\r` and `\t`; other control
characters below U+0020 get `\u00XX` in lower-case hex; U+2028 and U+2029 get
`\u2028` and `\u2029`. Every other character, including `/` and U+007F, is
written as is. A string or member name that is not well-formed UTF-8 is an
error.

Doubles are written with the shortest text that reads back as the same double
(`std::to_chars`). A whole value gets `.0`, so `1.0` writes as `1.0` and
`1e20` writes as `1e+20`. `-0.0` writes as `-0.0`. A NaN or an infinity is
an error: `json.non-finite`.

### Writer errors

The first error is kept and returned by `finish()`; later calls do nothing.
Misuse is `json.invalid-state`: a key outside an object, a value inside an
object without a key, two keys in a row, closing the wrong kind of container
or closing an object with a pending key, a second top-level value, and a
`finish()` with no value or with an open container.

## Your own types

A type takes part by providing two functions in its own namespace. They are
found by argument-dependent lookup, so no macro or registration is needed:

```cpp
void toJson(const Order& order, nacar::json::Writer& writer);
nacar::Result<Order> fromJson(const nacar::json::Value& json,
                              std::type_identity<Order>);
```

The second parameter is a tag. It lets the lookup find `fromJson` in the
namespace of `Order`, because `Value` alone would not. Write the body with the
helpers below.

- `encode(value)` returns `Result<std::string>` by calling `toJson`.
- `decode<T>(value)` returns `Result<T>` by calling `fromJson`.
- `field<T>(object, "name")` decodes one member. `field<T>(object, "name",
  reader)` uses a function `Result<T> reader(const Value&)`; use it for types
  that have no `fromJson`.
- Built in: `bool`, `std::int64_t`, `double`, `std::string`,
  `std::string_view` (writing), `std::vector<T>` for any `T` with the same
  two functions, and `Value` (writing).
- `int`, `unsigned` and `std::size_t` are not built in, because the conversion
  to `bool`, `std::int64_t` and `double` is ambiguous: write `std::int64_t`.
- A string literal does not compile as a value: a deleted `toJson(const char*)`
  stops it from being written as `bool`. Pass `std::string_view` or
  `std::string`.

### Error paths

A failed field decodes to `validate.invalid-fields`, the code `validate` uses
for form errors. Each failure is one `FieldError` in `fields`:

- `field` is the JSON path of the value that failed, written like
  `items[2].unitPrice.minor`: `.name` for a member, `[i]` for an element;
- `rule` is the definition that failed: `json.missing-field`, `json.wrong-kind`,
  or the definition the reader returned, such as `money.unknown-currency`.

A JSON body and a form therefore report errors in the same shape, and one
handler can map both. A non-object where an object is expected gives
`json.wrong-kind` with no `fields`; the field that holds it adds the path.

Decoding stops at the first failing field, so one result has one `FieldError`.
`validate` checks every field and lists all failures. This is a deliberate
difference: a JSON body is decoded in order, and the first error is enough to
reject it.

```cpp
nacar::Result<Line> fromJson(const nacar::json::Value& json,
                             std::type_identity<Line>)
{
  auto sku = nacar::json::field<std::string>(json, "sku");
  if (!sku) {
    return tl::unexpected<nacar::Error>{sku.error()};
  }
  auto unitPrice =
      nacar::json::field<nacar::Money>(json, "unitPrice", readMoney);
  if (!unitPrice) {
    return tl::unexpected<nacar::Error>{unitPrice.error()};
  }
  return Line{.sku = std::move(*sku), .unitPrice = *unitPrice};
}
```

The unit test `base-json-convert-test.cc` shows the full pattern for an order
with an array of lines, `Money`, `Instant` and `Uuid7`. It checks the JSON text,
the round trip, and paths such as `items[2].unitPrice.minor` and
`items[1].unitPrice`.

## Error catalog

All codes are `json.<name>` in `nacar::json_errors`.

| Constant | Code | Meaning |
|---|---|---|
| `INVALID_JSON` | `json.invalid-json` | Text breaks RFC 8259 |
| `TOO_LARGE` | `json.too-large` | Input over `MAX_INPUT_BYTES` |
| `TOO_DEEP` | `json.too-deep` | Nesting over `MAX_DEPTH` |
| `INVALID_UTF8` | `json.invalid-utf8` | Input, string or member name is not well-formed UTF-8 |
| `NON_FINITE` | `json.non-finite` | `writer.number` got NaN or an infinity |
| `WRONG_KIND` | `json.wrong-kind` | Accessor or decoder got another kind |
| `MISSING_FIELD` | `json.missing-field` | Member not found |
| `INTEGER_OUT_OF_RANGE` | `json.integer-out-of-range` | Integer literal does not fit int64 |
| `NUMBER_OUT_OF_RANGE` | `json.number-out-of-range` | Number does not convert to a double |
| `INVALID_STATE` | `json.invalid-state` | Writer used out of order |

## Conformance

The test data is [JSONTestSuite](https://github.com/nst/JSONTestSuite) by
Nicolas Seriot, at commit `1ef36fa01286573e846ac449e8683f8833c5b26a`. The
archive `JSONTestSuite-1ef36fa….tar.gz` has SHA-256
`32ab2fb37cc26679dbd9164dbb7053bcef10134643d53cb0cef45de7680dcdcc`.

- Full run over `test_parsing` (318 files): every `y_` file parses (95 of
  95), every `n_` file is rejected (188 of 188). The 35 `i_` files are
  implementation-defined: 10 are accepted (huge exponents and integers), 25
  are rejected (invalid UTF-8, lone surrogates, a byte order mark, and a
  500-level nesting that is over `MAX_DEPTH`).
- The repository keeps a curated subset of 90 of these files, unchanged, in
  `tests/data/json-test-suite` (38 `y_`, 44 `n_`, 8 `i_`). `base-json-suite-test.cc` checks that every
  `y_` file parses, every `n_` file is rejected and every `i_` file gets a
  definite answer.

## Fuzzing

`tests/fuzz/base-json-parse-fuzz.cc` runs under libFuzzer with
AddressSanitizer (fuzz preset, `NACAR_FUZZ=ON`, `NACAR_SANITIZE=address`). Seeds are in `tests/fuzz/corpus/base-json`: deep
nesting at and over the limit, huge numbers, invalid UTF-8, lone and reversed
surrogates, comments, trailing commas, and a byte order mark. Each input
checks that:

- a rejected input carries an error definition;
- every accessor agrees with `kind()`;
- `encode(parse(x))` parses, and encodes again to the same text.

## Not in this module

- Comments, trailing commas, NaN, infinities and JSON5. Only RFC 8259.
- Streaming, mutation of a parsed document, and key sorting.
- Converters for `Money`, `Instant` and `Uuid7`. The application writes them,
  as the test does, because the wire format is a product decision.
