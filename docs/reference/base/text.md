# nacar::base text

Module `base-text`: `include/nacar/base/text/{grapheme,text-errors,utf8}.hxx` and
`src/base/text/`. The functions are in namespace `nacar`.

## Graphemes

`graphemes`, `nextGraphemeBoundary`, `previousGraphemeBoundary` and `graphemeCount` split text
into extended grapheme clusters as defined by
[UAX #29](https://www.unicode.org/reports/tr29/), with the default boundary rules GB1 to GB999.
The segmentation calls `utf8proc_grapheme_break_stateful` of utf8proc 2.12.0. That version
implements Unicode 18.0.0, including rule GB9c (Indic conjunct breaks). `utf8proc_unicode_version()`
reports the version at run time.

The conformance test runs every one of the 853 data lines of
[GraphemeBreakTest-18.0.0.txt](https://www.unicode.org/Public/18.0.0/ucd/auxiliary/GraphemeBreakTest.txt),
checking the boundaries of `graphemes`, the forward walk of `nextGraphemeBoundary` and the backward
walk of `previousGraphemeBoundary`. The committed copy is `tests/data/unicode/GraphemeBreakTest-18.0.0.txt`;
`tests/data/unicode/README.txt` gives its URL, version and SHA-256.

Text is UTF-8 in `std::string_view`. Offsets are byte offsets into that text. A boundary is
0, the end of the text, or the offset where a cluster starts. Word and line segmentation are not
part of this module.

### API

| Function | Result | Behaviour |
|---|---|---|
| `graphemes(text)` | `Result<GraphemeRange>` | A forward range of `std::string_view` slices of `text`. The slices cover `text` exactly, in order, with no gaps and no copies. Empty text gives an empty range. |
| `nextGraphemeBoundary(text, offset)` | `Result<std::size_t>` | The first boundary after `offset`. |
| `previousGraphemeBoundary(text, offset)` | `Result<std::size_t>` | The last boundary before `offset`. |
| `graphemeCount(text)` | `Result<std::size_t>` | The number of clusters. Empty text has zero. |

`GraphemeRange` models `std::ranges::forward_range`, so it works with range-for and with the
`std::ranges` algorithms. The range holds a view of `text`: the caller keeps `text` alive while the
range or its slices are in use.

For caret movement, `offset` must already be a boundary. Walk forward from 0 with
`nextGraphemeBoundary` and backward from `text.size()` with `previousGraphemeBoundary`.

### Errors

| Code | When |
|---|---|
| `text.invalid-utf8` | `text` is not well-formed UTF-8. Every function checks this first, so it wins over an offset error. |
| `text.not-a-boundary` | `offset` lies inside a cluster or inside a UTF-8 sequence. |
| `text.offset-out-of-range` | `offset` is past the end of `text`. Also `nextGraphemeBoundary` at `text.size()`, which has no boundary after it, and `previousGraphemeBoundary` at 0, which has no boundary before it. Empty text has only offset 0, so both functions fail on it. |

Invalid UTF-8 never produces a replacement character. The UTF-8 rules are those of the Unicode
Standard, Table 3-7: no overlong forms, no surrogates, nothing above U+10FFFF, and no truncated
sequences.

### Complexity

- `graphemes` and `graphemeCount` take O(n) time, where n is the byte length of `text`, and O(1)
  extra memory. The iterator keeps the segmentation state.
- `nextGraphemeBoundary` and `previousGraphemeBoundary` take O(offset) time and O(1) extra memory.
  Each call segments from the start of `text` up to `offset`.

The cluster rules depend on the code points before a boundary: regional indicator pairs, emoji
ZWJ sequences and GB9c linkers. A boundary cannot be checked from the code points next to it, so
the two offset functions scan from the start of the text. This is a shortcut. Walking a whole text
with them costs O(n^2), so call them on one paragraph at a time, and walk a whole text with
`graphemes`, which is O(n). Upgrade to a cursor kept between calls if a profile shows caret
movement over long paragraphs is slow.
