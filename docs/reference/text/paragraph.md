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
After a `text.paragraph.too-wide` failure, the layout keeps the SheenBidi objects of the
failed analysis until the next call releases them (`paragraph-bidi.cc:34` and `:38`). The
failure itself takes four blocks from the system for its 8000-character input: two of 8 KB,
one of 64 KB, and one small block (32 B or 128 B, depending on the warm-up before it). Those blocks are cached once released, so they are
reused and not leaked. The alloc test warms the layout before the failure and then requires
that the next relayout allocates nothing. Without that warm-up, the next relayout misses once
(see "Pool limit, misses and cached memory" below).

Heap use, by source:

- C++ `operator new` on the relayout path: none. The test
  `tests/alloc/text-paragraph-alloc-test.cc` proves it with `nacar::test::allocationCount()`
  over 200 relayouts that alternate between 240 and 480 px. The same file covers one-,
  five- and forty-line paragraphs, a mixed bidi paragraph and a sweep of six widths.
  A control in the file shows that the first layout of a fresh object does allocate,
  so the counter does see this code.
- SheenBidi: no `malloc` call after warm-up. Every SheenBidi allocation goes through the
  allocator in "SheenBidi allocator" below. After one warm-up relayout, the alloc test
  records zero system allocations (`detail::poolStats()`) and zero `operator new` calls
  for each scenario above. The claim has a size limit: see "Pool limit, misses and cached
  memory" below.
- HarfBuzz: `shapeRunInto` (see [shaping](shaping.md)) reuses its buffer, and the shape
  plan is cached on the face after its first use. See "Measurements" for the `malloc`
  count that covers HarfBuzz as well.
- libunibreak: its library sources contain no `malloc`. See "Measurements".

### SheenBidi allocator

`src/text/paragraph/paragraph-allocator.cc` owns the allocator. The first call of
`BidiParagraph::analyze` runs `installSheenBidiAllocator()`, a function-local static,
so the installation runs once per process. It creates a protocol with
`SBAllocatorCreate` and makes it the default with `SBAllocatorSetDefault`. Nothing
replaces it afterwards.

- If `SBAllocatorGetDefault()` already returns an allocator when nacar installs, nacar
  keeps that allocator and does not replace it. `sheenBidiAllocatorInstalled()` then
  returns false, and the zero-allocation result does not hold in that process, because
  SheenBidi allocates through the host's allocator.
- Blocks come in power-of-two size classes from 32 bytes to 64 KiB. Each block has a
  16-byte header that holds its capacity and class, so a block freed on another thread
  still goes back to the right class. Blocks above 64 KiB go straight to `operator new`
  and `operator delete`.
- Each thread keeps one free list per class. A release pushes the block onto the
  releasing thread's list while that list holds fewer blocks than 256 KiB divided by the
  class size (at least one). Otherwise the block goes to `operator delete`. A thread therefore
  keeps at most 12 classes of 256 KiB, which is 3 MiB.
- Reallocation takes a block of the new class, copies the smaller of the old capacity
  and the new size, and frees the old block.
- A `thread_local` destructor frees the cached blocks when the thread exits. A release
  that runs after that destructor goes to `operator delete`.
- Scratch: the `allocateScratch` and `resetScratch` hooks are NULL. SheenBidi uses
  scratch for short-lived chunks while it creates an `SBParagraph` or an `SBLine`, and it
  resets the scratch at the end of each of those calls (`API/SBParagraph.c`,
  `API/SBLine.c`). With a NULL hook, `MemoryAllocateBlock` (`Core/Memory.c`) falls back
  to a block in the object's own list, which is freed when the object is finalized. Those
  blocks come from the pool, so they are reused like the others. An arena would need its
  own lifetime rule that matches SheenBidi's resets, and it would not reduce the number of
  system allocations after warm-up, so it is not built.

### Pool limit, misses and cached memory

- A pool miss happens when a layout needs more blocks of one class at once than the thread
  has cached. The pool never allocates ahead, so the first layout that reaches a new peak
  allocates once, and later layouts of the same shape allocate nothing. Sample: a layout at
  240 px after a 480 px layout. The cache then holds two 256-byte blocks, the `SBAlgorithm`
  and the `SBParagraph` of the 480 px analysis, which `BidiParagraph` released when the 240 px
  analysis started (`paragraph-bidi.cc:34` and `:38`). The 240 px layout needs a third block
  of that class for the `SBLine` that `visualRuns` creates in `SBParagraphCreateLine`
  (`paragraph-bidi.cc:111`, called from `placeParagraph` at `paragraph-place.cc:94`), and
  that block is released at `paragraph-bidi.cc:125`. The same miss happens with no failure
  at all, and the failure path holds no block of that class.
- Blocks above 64 KiB (`LARGEST_CLASS` in `paragraph-allocator.cc`) are never pooled. For
  the sample font at 16 px and 240 px width, a paragraph of ASCII characters relayouts with
  zero system allocations up to 10,918 characters, and with one system allocation per
  relayout for every length from 10,919 to 14,000 characters. The block that crosses the
  limit is the per-character array that SheenBidi allocates while it resolves the paragraph
  (`ResolveParagraph`, `API/SBParagraph.c:581`). Its request is 28 + 6 × N bytes for N
  characters, which is 65,536 bytes at 10,918 and 65,542 bytes at 10,919. The test "the pool
  limit is the only boundary: below it a relayout allocates nothing, above it only large
  blocks" finds the boundary by bisection. It checks each side by kind: below, no pooled
  or large allocation and no `operator new`; above, no pooled-class miss and at least one
  large block (`PoolStats::largeAllocations`). It also requires the boundary to equal the
  floor that 64 KiB and the request formula give, 10,918. The floor comes from the documented
  limit, not from `LARGEST_CLASS`, so halving that constant fails the test. The floor
  compares the request with the largest class, not with the 16-byte header, which the
  allocator adds on top of the class capacity. The number depends on SheenBidi's struct
  sizes, so it can differ on other platforms. The figures here were measured on x86_64 Linux.
- `detail::cacheStats()` reports the blocks and capacity bytes that the calling thread
  caches. Over the nine S2 corpus paragraphs at 240 and 480 px, and three cyclic
  paragraphs of 5, 200 and 10,918 characters, the cache peaked at 14 blocks and 75,360
  bytes. After every layout and the face are destroyed, it holds 16 blocks and 108,128
  bytes, and the outstanding pool blocks equal those 16 (the test "destroying every layout
  and face leaves only the blocks cached on this thread outstanding"). A block adds a
  16-byte header. The design bound is 12 classes of 256 KiB, which is 3 MiB. The peak is
  2.4 % of that bound, and the figure after destruction is 3.4 %. Both are under 1 % of the
  15 MB RSS budget, so the bound stays as it is.

### Symbols and linking

SheenBidi is linked statically (`libSheenBidi.a`, Conan `sheenbidi/3.1.0`, built with
`fPIC`). The paragraph module is built with `POSITION_INDEPENDENT_CODE`: its `thread_local`
caches cannot be linked into a shared object from non-PIC code, and the link fails with
`R_X86_64_TPOFF32`.

`libnacar` (`src/capi`) is a shared library. Its linker version script, generated from
`abi/nacar.symbols`, exports the `nacar_*` names and makes every other symbol local. The
library does not link the paragraph module yet, so its `nm -D` output has no `SB*`
symbols. The case that matters is a shared object that does link the module. A probe
that links the PIC paragraph module and `libSheenBidi.a` with the same kind of script
exports 0 `SB*` symbols, and the same probe without the script exports 51
(`nm -D --defined-only`). The script applies to ELF. The PE build skips the export list,
and the paragraph code marks no `dllexport` symbols.

## Measurements

Release build (`-O2 -DNDEBUG`, link-time optimization), gcc, on an AMD Ryzen 7
5825U, the CPU model that spike S2 measured on. A `bench` program, kept in
`build/scratch-paragraph`, not committed, lays out each corpus paragraph at 240 px
and 480 px. Each sample is 300 layouts, and each figure is the median of 5 samples.
"Warm" reuses one `ParagraphLayout`, and "fresh" makes a new one per call. The machine was shared during this run: the load average was about 20 on 16 cores, with
other sessions' builds running, so the times may be higher than on a quiet machine.
Three interleaved pairs compared the same release library with the pool and with the
pre-pool `paragraph-bidi.cc` (commit 68e0f10, no allocator installed). For 01-en at 240 px the
pre-pool build took 39 to 64 us and the pool 48 to 67 us, so the ranges overlap and this
machine shows no difference either way. A pooled allocate and release pair takes about 19 ns,
and a native `operator new` and `operator delete` pair takes 23 to 26 ns on the same machine.
The earlier quiet run gave 22.7 us, from before the pool and the PIC build. The cause of the
gap to today's figures was not isolated.

| Paragraph | Width | Glyphs | Lines | Warm us | Fresh us | malloc per relayout | operator new per relayout |
|---|---|---|---|---|---|---|---|
| 01-en | 240 | 155 | 6 | 73.9 | 75.6 | 0 | 0 |
| 01-en | 480 | 155 | 3 | 68.5 | 48.7 | 0 | 0 |
| 02-ar-numbers | 240 | 154 | 4 | 102.0 | 102.0 | 0 | 0 |
| 02-ar-numbers | 480 | 154 | 2 | 89.3 | 99.4 | 0 | 0 |
| 03-he | 240 | 93 | 4 | 36.4 | 43.6 | 0 | 0 |
| 03-he | 480 | 93 | 2 | 35.4 | 37.3 | 0 | 0 |
| 04-hi | 240 | 104 | 5 | 41.2 | 46.9 | 0 | 0 |
| 04-hi | 480 | 104 | 2 | 40.1 | 54.7 | 0 | 0 |
| 05-th | 240 | 104 | 5 | 63.7 | 61.7 | 0 | 0 |
| 05-th | 480 | 104 | 3 | 55.3 | 64.6 | 0 | 0 |
| 06-zh | 240 | 50 | 2 | 31.7 | 34.6 | 0 | 0 |
| 06-zh | 480 | 50 | 1 | 22.3 | 21.0 | 0 | 0 |
| 07-emoji-zwj | 240 | 86 | 3 | 31.2 | 34.1 | 0 | 0 |
| 07-emoji-zwj | 480 | 86 | 2 | 33.4 | 41.7 | 0 | 0 |
| 08-combining | 240 | 106 | 5 | 46.7 | 59.8 | 0 | 0 |
| 08-combining | 480 | 106 | 2 | 56.7 | 60.8 | 0 | 0 |
| 09-mixed-bidi | 240 | 129 | 5 | 71.0 | 43.2 | 0 | 0 |
| 09-mixed-bidi | 480 | 129 | 3 | 66.1 | 56.6 | 0 | 0 |

Output bytes: `PlacedGlyph` is 20 bytes, `ParagraphLine` 28 bytes and
`GraphemeCell` 20 bytes. The output total is the three record kinds together,
divided by the glyph count and by the line count. Over the 18 layouts that gives 31
to 41 bytes per glyph and 668 to 2778 bytes per line. Vector capacity is not
counted.

For the comparison with spike S2 (section 8.9 of [the S2 report](../../spikes/s2-text.md)),
S2's prototype, which used ICU for bidi and breaking, took 47.1 us for 01-en at 240 px
and 51.6 us for 02-ar-numbers on the same CPU model. These figures are not comparable
with the table, because the table was taken at a high load and the S2 harness was not
rebuilt here. The S2 ratio over Pango (3.3x to 7.4x) is not measured on this machine.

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
- The SheenBidi allocator is installed by the first paragraph call. If the host set
  another SheenBidi default before that, nacar keeps it, and the relayout allocation
  guarantee does not apply in that process (see "SheenBidi allocator").
- The relayout allocation guarantee covers the sample font's paragraphs up to 10,918
  ASCII characters at 240 px. Longer paragraphs make one system allocation per relayout
  (see "Pool limit, misses and cached memory").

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
- `tests/alloc/text-paragraph-alloc-test.cc`: the relayout allocation proof, for
  `operator new` and for the pool's system allocations, and a cold-thread control. The
  failure case warms the layout before the failure and then requires a relayout with no
  system allocation. The pool limit is found by bisection, checked by kind on both sides,
  and checked against its floor (see "Pool limit, misses and cached memory"). The leak
  identity is checked after every layout and the face are destroyed.
- `tests/unit/text-paragraph-allocator-test.cc`: block capacity, reuse after free,
  reallocation keeps the bytes it held, the per-class cache bound, release when a thread
  exits, large blocks, and installation.
- `tests/unit/text-paragraph-concurrency-test.cc`: two threads relayout the same
  paragraph, each with its own face, and their line starts match the single-thread
  result. The test also runs under the TSan preset.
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
