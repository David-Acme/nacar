# nacar::text paragraph layout

Module `text-paragraph`: `src/text/paragraph/`, CMake target `nacar_text_paragraph`.
It is private: headers are included with quotes from the `src/` root, and there is
no public header yet. The module lays out one paragraph of UTF-8 text into lines
of glyphs at a width, and answers caret, hit test and selection queries on the
result. It follows [ADR 0010](../../decisions/0010-paragraph-layout.md): nacar
lays out paragraphs itself, on HarfBuzz, FreeType, SheenBidi and libunibreak.

## Libraries

| Library | Version | License used | Source |
|---|---|---|---|
| SheenBidi | 3.1.0 | Apache-2.0 | https://github.com/Tehreer/SheenBidi |
| libunibreak | 8.0.1 | Zlib | https://github.com/adah1972/libunibreak |

Both come from local Conan recipes in `conan/recipes/recipes/sheenbidi` and
`conan/recipes/recipes/libunibreak`, pinned in `conanfile.py`. Neither is on Conan
Center (ADR 0010, Decision 3). The recipes fetch the release tarballs by SHA-256:
SheenBidi `623545ee563622f60e87a8bdb9c4ae708d979416dcaad10d497ac06c5cd5dac1` and
libunibreak `96e9074daf1f45ae9ddf461b5a9801991a6fe8b2025ea786486e0e023c34a2c5`.
SheenBidi is built as a static library with its unity source file; libunibreak
is built from its nine library sources listed in `conan/recipes/recipes/libunibreak/all/CMakeLists.txt`.
Their licence texts are in `docs/THIRD-PARTY-NOTICES.md`.

The module also uses `nacar::graphemes` (utf8proc) for grapheme cells, and
`FontFace` for shaping and metrics.

## Pipeline

`layoutParagraph(ParagraphParams, ParagraphLayout&)` runs four steps. Each step
clears and refills the state of the layout, so the same `ParagraphLayout` can be
reused.

1. Validation. The size must be accepted by `fontScaleFromPixels`. The width must
   be finite, at least 0 and at most 1048576 px. The text must be at most
   `INT32_MAX` bytes and valid UTF-8.
2. Analysis (`paragraph-analyze.cc`). SheenBidi runs UAX #9 for the paragraph.
   The base level comes from the direction: `ltr` is 0, `rtl` is 1, and
   `automatic` takes the first strong character (LTR when there is none). The text
   is split into items where the bidi level or the strong script changes. Neutral
   scripts (Common, Inherited, Unknown) join the item around them. Each item is
   shaped with `shapeRunInto` in the direction of its level parity and with the ISO
   15924 tag of its script.
3. Breaking (`paragraph-break.cc`). libunibreak runs UAX #14 over the UTF-8 bytes,
   and each grapheme cell takes the break value after its last byte. Each cell's
   width is taken from the shaped glyph advances, with hanging whitespace excluded
   (see below). A greedy fit takes the longest prefix that fits at an allowed break,
   and a mandatory break closes the line. A word wider than the line is split at the
   last grapheme boundary that fits (an emergency break). A single grapheme wider
   than the line stays alone on its line.
4. Placement (`paragraph-place.cc`). Each line takes its visual order from
   SheenBidi (rule L2), so glyphs run left to right in the order they are drawn.
   Glyphs are placed back to back. Alignment (`start`, `end`, `center`) moves the
   line by the slack `width - contentWidth`. `start` aligns to the left in LTR and
   to the right in RTL, and `end` is the opposite. Line tops are `index * lineHeight`.
   Metrics come from the face: `ascent = scaled(ascender)`, `descent =
   -scaled(descender)`, and `lineHeight = ascent + descent + scaled(lineGap)`.

### Hanging whitespace

Trailing whitespace at a line end hangs. It has glyphs, but it takes no advance,
and it is not counted in `contentWidth`. A cell is hanging when it is U+0020, U+0009
or a Zs character other than U+00A0, U+2007 and U+202F. Those three are not
hanging, because they are not breakable spaces.

### Emergency breaks

An emergency break closes the line at a grapheme boundary, never inside a
grapheme. The line keeps at least one grapheme, so a grapheme wider than the
width still makes progress.

## API

- `ParagraphParams{face, sizePx, text, widthPx, direction, alignment}`. `direction`
  is `automatic`, `ltr` or `rtl`. `alignment` is `start`, `end` or `center`.
- `ParagraphLayout`: `lines()`, `glyphs()`, `cells()`, `ascent()`, `descent()`,
  `lineHeight()`, `width()` (the widest line's content), `height()` (lines times
  line height), `rightToLeft()` and `textSize()`. Positions and widths are
  `int32` in 1/64 px, and the origin of the paragraph is at the top left.
- `ParagraphLine{textBegin, textEnd, glyphBegin, glyphEnd, origin, contentWidth,
  top}`. Its glyphs are `glyphs()[glyphBegin, glyphEnd)`.
- `PlacedGlyph{glyphId, cluster, x, y, advance}`. `cluster` is the UTF-8 byte
  offset of the glyph's cluster in the paragraph. `y` is the baseline.
- `GraphemeCell{textBegin, line, left, right, rightToLeft}`. One cell per grapheme,
  ordered by `textBegin`. `left` and `right` are the extent of its glyphs, and
  a cell with no glyph of its own (a ligature part, for example) has zero width at
  the left of the previous cell on its line.
- `caretPosition(layout, offset)` returns `Caret{x, top, height, line}`.
- `hitTest(layout, LayoutPoint{x, y})` returns a byte offset.
- `selectionRects(layout, SelectionRange{begin, end})` returns `LayoutRect{left,
  top, right, bottom}` per line.

### Carets

There is one caret per grapheme boundary. The caret at a boundary sits at the
leading edge of the grapheme that starts there: its left edge in LTR and its
right edge in RTL. The caret at the end of the text sits at the trailing edge of
the last grapheme. In an empty paragraph it sits at the origin of the first line.
An offset that is not a grapheme boundary is `text.paragraph.not-a-boundary`.
An offset past the end is `text.paragraph.offset-out-of-range`.
A layout with no lines (never laid out, or its last `layoutParagraph` call failed)
has no carets: `caretPosition` returns `text.paragraph.not-laid-out`.

A boundary at the end of a line and at the start of the next line is one offset,
so it has one caret, on the next line.

### Hit tests

The line is the one that contains `y`, clamped to the first and the last line. The
result is the boundary whose caret is nearest in x. Each boundary of the line counts,
and the line's end counts as one more candidate. On a tie the later candidate wins.
Points left of or right of the text return the nearest edge. An empty paragraph
returns 0. A layout with no lines returns 0 too.

### Selection

For a range `[begin, end)` the cells of each line are taken, the cells with no
width are dropped, and the rest is sorted by left edge. Cells that touch
one another on the same line are merged into one rectangle. A logical range that
crosses a direction change can give two rectangles on one line, because the
visual pieces are not adjacent. Both offsets must be boundaries (or the end of the
text). An empty range returns no rectangles.

## Errors

| Code | When |
|---|---|
| `text.paragraph.invalid-utf8` | The text is not well-formed UTF-8. |
| `text.paragraph.text-too-long` | More than `INT32_MAX` bytes. |
| `text.paragraph.invalid-width` | The width is NaN, infinite, negative or above 1048576 px. |
| `text.paragraph.multiple-paragraphs` | A paragraph separator (for example U+000A) is inside the text. One call lays out one paragraph. |
| `text.paragraph.too-wide` | A position or a line top does not fit 30 bits (see "Limits"). |
| `text.paragraph.bidi-failed` | SheenBidi cannot create the paragraph or a line. |
| `text.paragraph.offset-out-of-range` | A caret or selection offset is past the text, or a selection is reversed. |
| `text.paragraph.not-a-boundary` | A caret or selection offset is inside a grapheme. |
| `text.paragraph.not-laid-out` | A caret is asked of a layout with no lines: it was never laid out, or its last `layoutParagraph` call failed. |

A size that `fontScaleFromPixels` rejects returns that font error (`font.invalid-size`).

## Memory model

The caller owns the `ParagraphLayout` and reuses it. A layout of a paragraph that is
laid out again, at the same width or another one, reuses the capacity of its
vectors. `shapeRunInto` (see [shaping](shaping.md)) keeps its HarfBuzz buffer in a
`ShapeScratch` that the layout also owns.

A call to `layoutParagraph` that returns an error leaves the layout empty: every span
is empty, `textSize()` and the metrics are zero, and the vectors keep their capacity.
The next successful layout still allocates no C++ heap memory after a failure; the
alloc test checks this after a `text.paragraph.too-wide` failure.

Heap use, by source:

- C++ `operator new` on the relayout path: none. The test
  `tests/alloc/text-paragraph-alloc-test.cc` proves it with `nacar::test::allocationCount()`
  over 200 relayouts that alternate between 240 and 480 px. A control in the same
  file shows that the first layout of a fresh object does allocate, so the counter
  does see this code.
- SheenBidi allocates through `malloc`, and the counter does not see that, because
  it is not `operator new`. Measured with a `malloc` counter in the release build
  (see "Measurements"): a relayout makes two `malloc` calls plus one per line, in all
  18 measured layouts. That count matches one call for the algorithm, one for the
  paragraph, and one per line object. This attribution is an inference from the
  count, not a trace of each call.
- HarfBuzz: the count matches the SheenBidi pattern alone, so no HarfBuzz `malloc`
  call shows on this path. `shapeRunInto` reuses the buffer, and the shape plan is
  cached on the face after its first use. This is an inference from the count.
- libunibreak: its library sources contain no `malloc`, and the count shows no
  extra call for it. This is an inference from the source and the count.

## Measurements

Release build (`-O2 -DNDEBUG`, link-time optimization), gcc, on an AMD Ryzen 7
5825U, the CPU model that spike S2 measured on. A `bench` program, kept in
`build/scratch-paragraph`, not committed, lays out each corpus paragraph at 240 px
and 480 px. Each sample is 300 layouts, and each figure is the median of 5 samples.
"Warm" reuses one `ParagraphLayout`, and "fresh" makes a new one per call. The
No load control was done; the times carry the machine's background noise.

| Paragraph | Width | Glyphs | Lines | Warm us | Fresh us | malloc per relayout | operator new per relayout |
|---|---|---|---|---|---|---|---|
| 01-en | 240 | 155 | 6 | 22.7 | 25.7 | 8 | 0 |
| 01-en | 480 | 155 | 3 | 24.6 | 27.5 | 5 | 0 |
| 02-ar-numbers | 240 | 154 | 4 | 35.8 | 36.1 | 6 | 0 |
| 02-ar-numbers | 480 | 154 | 2 | 34.1 | 35.6 | 4 | 0 |
| 03-he | 240 | 93 | 4 | 16.9 | 18.2 | 6 | 0 |
| 03-he | 480 | 93 | 2 | 16.6 | 17.9 | 4 | 0 |
| 04-hi | 240 | 104 | 5 | 21.8 | 23.6 | 7 | 0 |
| 04-hi | 480 | 104 | 2 | 21.2 | 22.0 | 4 | 0 |
| 05-th | 240 | 104 | 5 | 23.1 | 24.4 | 7 | 0 |
| 05-th | 480 | 104 | 3 | 22.7 | 24.0 | 5 | 0 |
| 06-zh | 240 | 50 | 2 | 11.2 | 12.3 | 4 | 0 |
| 06-zh | 480 | 50 | 1 | 11.1 | 12.0 | 3 | 0 |
| 07-emoji-zwj | 240 | 86 | 3 | 16.7 | 18.5 | 5 | 0 |
| 07-emoji-zwj | 480 | 86 | 2 | 17.0 | 18.0 | 4 | 0 |
| 08-combining | 240 | 106 | 5 | 20.8 | 22.3 | 7 | 0 |
| 08-combining | 480 | 106 | 2 | 20.1 | 21.4 | 4 | 0 |
| 09-mixed-bidi | 240 | 129 | 5 | 23.6 | 25.6 | 7 | 0 |
| 09-mixed-bidi | 480 | 129 | 3 | 23.8 | 25.4 | 5 | 0 |

Output bytes: `PlacedGlyph` is 20 bytes, `ParagraphLine` 28 bytes and
`GraphemeCell` 20 bytes. The output total is the three record kinds together,
divided by the glyph count and by the line count. Over the 18 layouts that gives 31
to 41 bytes per glyph and 668 to 2778 bytes per line. Vector capacity is not
counted.

For the comparison with spike S2 (section 8.9 of [the S2 report](../../spikes/s2-text.md)),
S2's prototype, which used ICU for bidi and breaking, took 47.1 us for 01-en at
240 px on the same CPU model, and 51.6 us for 02-ar-numbers. Here 01-en takes 22.7
us warm and 02-ar-numbers 35.8 us. The S2 harness is not rebuilt here, its load
differed, and the S2 Pango figures were not repeated, so this is not a measured
ratio. The S2 ratio over Pango (3.3x to 7.4x) is not measured on this machine.

### Binary size

Stripped executables, built with the same flags (`-O2`, link-time optimization,
`--gc-sections`, `-s`). Each probe calls the library's entry points, and the
difference from the empty program is what the library adds to a binary that
uses it:

| Program | Stripped bytes | Added |
|---|---|---|
| Empty C program | 14,240 | 0 |
| Empty C++ program | 14,240 | 0 |
| SheenBidi probe (create algorithm, paragraph and line, release) | 96,608 | 82,368 |
| libunibreak probe (`set_linebreaks_utf8`) | 112,864 | 98,624 |
| Paragraph layout, `layoutParagraph` with HarfBuzz, FreeType, utf8proc, SheenBidi and libunibreak | 3,376,160 | 3,361,920 |

The libunibreak figure is mostly its tables. Its largest read-only symbols are the
BMP line-break property table (`lb_prop_bmp`, 64 KB), the supplementary table
(9 KB), `baTable` (6 KB) and `eaw_prop` (3.8 KB). The SheenBidi probe uses only the
entry points above, and the paragraph module uses more of SheenBidi, so its
SheenBidi share is larger than this figure. That share was not isolated. The paragraph figure is the sum of the
module and its libraries. It is not split between them, and it carries no ICU data
file, which the S2 prototype needed (33 MB, see the S2 report, section 8.12).

## Limits

- Positions are `int32` in 1/64 px, so the line tops and the line widths must
  stay below 2^30 units. Font sizes are at most 4096 px and widths at most 1048576 px.
- A paragraph is one call. Paragraph separators are rejected, not split.

## Tests

- `tests/unit/text-paragraph-layout-test.cc`: empty and space-only paragraphs,
  line height from the face metrics, wrapping, hanging whitespace, emergency breaks,
  alignment, automatic direction, and the error codes.
- `tests/unit/text-paragraph-bidi-test.cc`: visual order in LTR and RTL, glyph
  placement, carets at both edges of RTL and LTR graphemes, hit tests, and
  selections.
- `tests/unit/text-paragraph-corpus-test.cc`: the nine S2 corpus paragraphs at
  240 px and 480 px (contiguous lines, glyph ranges, cell order, carets), and golden
  line starts for the four paragraphs the test font covers (01, 02, 03 and 09).
- `tests/alloc/text-paragraph-alloc-test.cc`: the relayout allocation proof.
- `tests/fuzz/text-paragraph-fuzz.cc` (`nacar-fuzz-text-paragraph`): random bytes
  choose size, width, direction and alignment, and the text is the rest of the
  input. The target checks the layout invariants and the query results.

The test font `tests/data/text/fonts/nacar-test-bidi.ttf` is a subset of Noto
Sans, Noto Sans Arabic and Noto Sans Hebrew (OFL-1.1, see `OFL.txt` beside it).
It covers every non-space character of corpus files 01, 02, 03 and 09.

### Golden line breaks

Each golden break was checked by measurement. For every line but the last, the
width of the line plus the next word was measured, and it is above the line width
in all eight cases. The corpus test has the line starts of 01 at 240 and 480 px, of
02 and 03 at 240 and 480 px, and of 09 at 240 and 480 px.

## Not tested

- Corpus files 04 (Hindi), 05 (Thai), 06 (Chinese), 07 (emoji ZWJ) and 08
  (combining marks) have no golden breaks: the test font has no glyphs for them.
  They are checked only by the invariants, at two widths.
- Thai dictionary segmentation: libunibreak has no dictionary, so Thai breaks
  follow UAX #14 only (ADR 0010, Decision 4).
- Emoji and colour glyphs (COLR v1, sbix, CBDT).
- Scripts other than those in the corpus.

## Not decided

These are open items of ADR 0010 (Decision 4) and are not implemented:

- Ligature carets: the caret inside a ligature is at the start or end of the
  ligature cell. GDEF ligature caret positions (`hb_ot_layout_get_ligature_carets`)
  are not read.
- Thai dictionary segmentation (the dictionary source is not chosen).
- Emoji: one glyph per ZWJ sequence is the font's business. No COLR v1 font is tested.
- Font fallback for characters the primary font does not cover.
- System font discovery.
- IME composition ranges and rectangles.
- Rich text (more than one style in a paragraph).
- Pooled allocator for the `malloc` calls that remain on relayout (two per relayout
  plus one per line, see Memory model). SheenBidi 3.1 has `SBAllocatorCreate` and
  `SBAllocatorSetDefault`, with block and scratch hooks (`SheenBidi/SBAllocator.h`).
  A pool would make relayout malloc-free, but the default allocator is process-global
  state, so this is an option only and is not built.
