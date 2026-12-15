# S2: paragraph layout on an own stack or on native layout

Status: measurement report behind ADR 0010 (Proposed). Branch `spike-s2-text`,
base `17ed14f`, measured 2026-12-15 on the machine described in section 3.
Code: `spikes/s2-text/`. Raw results: `spikes/s2-text/results/`.

## 1. Question

Proposal section 14 and the F0 row of section 26: should nacar lay out text
paragraphs itself (HarfBuzz for shaping, a bidi engine, UAX #14 line breaking,
FreeType for rasterization), or use each platform's layout (DirectWrite on
Windows, Core Text on Apple, Pango on Linux, Android Minikin through the NDK)?
The decision criteria are correctness, speed, size and control: caret
positions, hit testing, selection rectangles and IME composition ranges.

Scope note: the brief named sections 14 and 26. I also read sections 22, 28 and
Appendix C of the proposal while locating them. The only thing taken from them
is the ADR numbering conflict in section 9.

## 2. Result

- Speed: the prototype lays out a paragraph 3.3x to 7.4x faster than Pango
  (section 8.9), and a 10,000-label batch about 2.1x faster (section 8.10). The
  measurements ran on a shared machine (section 3), so read the ratios as
  indicative.
- Memory: during the label batch, peak RSS grew by about 4 MB in the prototype
  and by about 7 MB in Pango (section 8.11).
- Size: the prototype executable is 5.4 MB stripped and needs ICU's 33 MB data
  file at runtime. The Pango executable is 0.4 MB and depends on a 15.2 MB set of
  shared libraries that a Linux desktop already has (section 8.12).
- Correctness: line breaks match Pango on 7 of 9 corpus paragraphs at every
  tested width. The two that differ are Thai (dictionary segmentation) and emoji
  ZWJ sequences. Caret edges differ in 342 of 2538 comparable cells. The largest
  group is the emoji ZWJ paragraph (150 cells), then Hindi (85, not diagnosed).
  Hit tests differ in 377 of 1692 cases; the causes seen so far are ligature
  splits, the grapheme-boundary convention, and one Pango past-end result that
  contradicts its own documentation (section 8.6). The share of each cause was
  not counted.
- Control: the prototype produces per-grapheme carets, hit tests and selection
  rectangles from one data model. The native APIs expose the same information
  with different conventions (section 6).
- Recommendation: own paragraph layout on HarfBuzz and ICU, with fallback
  candidates and IME rectangles supplied by each platform, subject to the
  conditions in ADR 0010.

## 3. Machine and versions

Hardware (raw `lscpu` lines, run on this machine):

```
Model name:                              AMD Ryzen 7 5825U with Radeon Graphics
CPU(s):                                  16
Thread(s) per core:                      2
Core(s) per socket:                      8
CPU max MHz:                             4547.9458
CPU(s) scaling MHz:                      58%
```

Memory (`free -g`): 30 GB total. Kernel: `Linux 6.18.63-2-lts x86_64`.

GPU, from `vulkaninfo --summary` run with `DISPLAY` and `WAYLAND_DISPLAY` unset:

```
deviceType         = PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU
deviceName         = AMD Radeon Graphics (RADV RENOIR)
driverName         = radv
driverInfo         = Mesa 26.2.7-arch1.1
```

Toolchain: gcc 16.2.1 (`gcc --version`), clang 23.1.5, cmake 3.31.6, Ninja
1.13.2, Conan 2.30.0. Build type Release with `-Wall -Wextra`, C++20, no
extensions.

Libraries used by the prototype (Conan Center, pinned in
`spikes/s2-text/conanfile.txt`): HarfBuzz 15.0.0, ICU 78.2, FreeType 2.15.0,
utf8proc 2.12.0. HarfBuzz is built with `with_glib=False`.

Libraries used by the Pango side (system, read-only, from `pkg-config
--modversion`): pango 1.58.2, harfbuzz 15.1.0, fribidi 1.0.18, icu-uc 78.3,
libthai 0.1.30, fontconfig 2.18.3, cairo 1.18.6, freetype2 26.7.20 (libtool
version as reported by pkg-config), glib-2.0 2.90.1.

Fonts: DejaVu Sans, Noto Sans Arabic, Noto Sans Devanagari, Noto Sans Thai,
Noto Sans CJK JP, Noto Color Emoji (CBDT). No regular Hebrew face is installed,
so Hebrew falls back to DejaVu Sans on both sides. Both sides see exactly these
six files (section 4.3).

Load: the machine was shared with other agents. Paragraph rounds sampled
`/proc/loadavg` at 18.13 to 16.12. Label rounds ran at roughly 19 to 23 (sampled
in the shell, not written to a file). Benchmark spreads are wide for that
reason; section 8 reports the full spread, not only the median.

## 4. Method

### 4.1 Prototype (`spikes/s2-text/src/text-stack.cc`)

1. Font chain: up to six faces. Each face is loaded with FreeType (for cmap
   coverage) and with HarfBuzz native font functions
   (`hb_face_create_from_file_or_fail`, `hb_font_create`, scale 16384, that is
   16 px at 1024 units per em). FreeType advances are not used: hb-ft advances
   are quantized to 1/64 px, and the switch to native HarfBuzz font functions
   removed most of the early cell mismatches (counts from intermediate runs were
   not kept).
2. Itemization: by script (ICU `uscript_getScript`), and by bidi level (ICU
   `ubidi`). Default-ignorable code points and combining marks inherit the face
   of the previous character. Neutral script inherits when the previous face
   covers it.
3. Shaping: HarfBuzz `hb_shape` per run, with direction and script from the run.
4. Line breaking: ICU `ubrk` line iterator (root locale), then greedy fitting
   over prefix sums of cluster advances. Trailing whitespace hangs with zero
   width.
5. Visual order: UAX #9 rule L2 over run segments. Paragraphs whose base
   direction is RTL are right-aligned (shift = width minus total advance).
6. Caret candidates: one per grapheme boundary (utf8proc grapheme breaks). A
   hit test returns the nearest grapheme boundary. Selection rectangles are built
   from cells and merged when they touch.

### 4.2 Pango driver (`spikes/s2-text/src/main-pango.cc`)

Pango 1.58.2 with pangocairo. Font size 16 px (absolute). Settings:
`pango_context_set_round_glyph_positions(FALSE)`, cairo font options with hint
metrics off, hint style none and gray antialiasing, wrap mode word.

- Cells: `pango_layout_index_to_pos`, edges normalized to min and max, because
  Pango reports RTL cells with negative width.
- Hit tests: `pango_layout_xy_to_index`, with y at the midpoint of the line
  (`pango_layout_iter_get_line_extents`). The `trailing` output is applied with
  the next grapheme boundary.
- Selection: `pango_layout_line_get_x_ranges`. Zero-width ranges are dropped.

### 4.3 Shared inputs

- Corpus (`spikes/s2-text/corpus/`, one paragraph per file): 01 English, 02
  Arabic with numbers, 03 Hebrew, 04 Hindi (Devanagari conjuncts), 05 Thai, 06
  Chinese, 07 emoji ZWJ sequences, 08 combining marks (decomposed Latin and Thai
  SARA AM), 09 mixed bidi.
- Widths: 120, 240 and 480 px. Hit x positions: -3, 0, 10, 25, 50, 75, 100, 150,
  200, 300, 400, 500 px. Selection range: a fixed sub-range per paragraph.
- Font set: `FONTCONFIG_FILE` points at `build/scratch-s2/fonts.conf`, which lists
  one directory of symlinks to the six font files. The prototype hard-codes the
  same six paths (`main-ours.cc`).

### 4.4 Comparison (`spikes/s2-text/tools/compare.py`)

For each corpus file and width: line count, break offsets, cell edges (tolerance
0.01 px), hit results and selection rectangles. The DETAILS section of
`compare.txt` lists at most 60 lines per category. The counts in the tables are
complete, not capped.

### 4.5 Benchmarks

- `bench-labels`: 10,000 labels of the form `Pedido NNNNN - word word`, laid
  out at 180 px. Seven repeats per process run.
- `bench-para`: each corpus paragraph at 240 px, 300 iterations per repeat, seven
  repeats per process run.
- Three interleaved rounds (ours, Pango, Pango reuse) give 21 samples per
  variant. Reported: median, minimum and maximum over the 21 samples
  (`tools/summarize-bench.py`).
- Memory: `getrusage` `ru_maxrss` sampled before and after the label loop, inside
  the process.

Not like for like, and reported as such: the Pango paragraph loop also calls
`graphemeStarts` (utf8proc) once per iteration and creates a new `PangoLayout`
per iteration. The prototype reuses its font chain and builds no layout object.
The Pango reuse variant shares one `PangoLayout` for the label batch
(`main-pango.cc`, `runBenchLabels`). The cost of the extra grapheme pass was not
measured separately.

## 5. Reproduction

Run from the worktree root. Every build and run goes through the memory cap.

```sh
export CAP=~/.local/bin/nacar-capped
export LANG=en_US.UTF-8
unset DISPLAY WAYLAND_DISPLAY
# ICU data folder from the Conan package (a runtime dependency; see section 8.12)
export ICU_DATA=$(dirname $(find $HOME/.conan2/p -name icudt78l.dat | head -1))
export FONTCONFIG_FILE=$PWD/build/scratch-s2/fonts.conf

$CAP conan install spikes/s2-text --output-folder=build/scratch-s2/conan-clean \
  -s build_type=Release -s compiler.cppstd=20 --build=missing \
  -o "harfbuzz/*:with_glib=False" -c tools.build:jobs=2

cmake -S spikes/s2-text -B build/scratch-s2/clean-check -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/build/scratch-s2/conan-clean/conan_toolchain.cmake \
  -DCMAKE_PREFIX_PATH=$PWD/build/scratch-s2/conan-clean
$CAP cmake --build build/scratch-s2/clean-check -j 2
```

The fonts folder and fontconfig file are created once:

```sh
mkdir -p build/scratch-s2/fonts build/scratch-s2/fc-cache
ln -sf /usr/share/fonts/TTF/DejaVuSans.ttf build/scratch-s2/fonts/
ln -sf /usr/share/fonts/noto/NotoSansArabic-Regular.ttf build/scratch-s2/fonts/
ln -sf /usr/share/fonts/noto/NotoSansDevanagari-Regular.ttf build/scratch-s2/fonts/
ln -sf /usr/share/fonts/noto/NotoSansThai-Regular.ttf build/scratch-s2/fonts/
ln -sf /usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc build/scratch-s2/fonts/
ln -sf /usr/share/fonts/noto/NotoColorEmoji.ttf build/scratch-s2/fonts/
# build/scratch-s2/fonts.conf: <dir>build/scratch-s2/fonts</dir> and <cachedir>build/scratch-s2/fc-cache</cachedir>
```

The measurements were taken from `build/scratch-s2/cmake-release` (same
configuration). `clean-check` produces binaries of identical size (section 8.1)
and passes the same self-check (section 8.2).

Measurement commands (B is the build folder):

```sh
B=build/scratch-s2/cmake-release
$CAP $B/s2-ours corpus spikes/s2-text/corpus/*.txt > build/scratch-s2/ours.tsv
$CAP $B/s2-pango corpus spikes/s2-text/corpus/*.txt > build/scratch-s2/pango.tsv
python3 spikes/s2-text/tools/compare.py build/scratch-s2/ours.tsv build/scratch-s2/pango.tsv > build/scratch-s2/compare.txt
$CAP $B/s2-ours selfcheck spikes/s2-text/corpus/*.txt
$CAP $B/s2-ours raster
for r in 1 2 3; do
  $CAP $B/s2-ours bench-labels 7 > build/scratch-s2/bench-labels-ours.r$r.tsv
  $CAP $B/s2-pango bench-labels 7 > build/scratch-s2/bench-labels-pango.r$r.tsv
  $CAP $B/s2-pango bench-labels 7 reuse > build/scratch-s2/bench-labels-pango-reuse.r$r.tsv
  $CAP $B/s2-ours bench-para 7 spikes/s2-text/corpus/*.txt > build/scratch-s2/bench-para-ours.r$r.tsv
  $CAP $B/s2-pango bench-para 7 spikes/s2-text/corpus/*.txt > build/scratch-s2/bench-para-pango.r$r.tsv
done
python3 spikes/s2-text/tools/summarize-bench.py build/scratch-s2 > build/scratch-s2/bench-summary.txt
```

Checksums of the two uncommitted corpus outputs (regenerate and compare):

```
683916ca8aa1873629a0940ec8ea34988cae4342d0cf6a61fe5e225f55046a99  build/scratch-s2/ours.tsv
c98e28de81b7e9442741df68cfa3e10cd4ec0a88f1268a5e0db984cae7ef2868  build/scratch-s2/pango.tsv
```

## 6. Platform APIs (research)

Sources were fetched in this pass unless the status column says otherwise.
The two Apple pages fetched in this pass did not render their body text (the
fetch returned only the title), so Core Text and NSTextInputClient are marked as
unverified. An earlier pass also got 404 for several Core Text pages.

| Platform | Caret position | Hit test | Selection rectangles | IME composition and candidate placement | Status |
|---|---|---|---|---|---|
| DirectWrite | `HitTestTextPosition(textPosition, isTrailingHit)` returns the pixel location of the leading or trailing side of a text position | `HitTestPoint(x, y)` returns `isTrailingHit` and `isInside`; when outside, the nearest edge is returned | `HitTestTextRange(textPosition, textLength, originX, originY, metrics, max, actual)`; returns `E_NOT_SUFFICIENT_BUFFER` and the needed count when the buffer is small | Not in DirectWrite. TSF `ITfContextView::GetTextExt` returns the bounding box of a range in screen coordinates, `{0,0,0,0}` with S_OK when not visible, and `TS_E_NOLAYOUT` when there is no layout | Verified (the four Microsoft Learn pages). Text position unit is not stated in the pages read. Costs and caching not verified |
| DirectWrite line breaks | `AnalyzeLineBreakpoints(source, pos, len, sink)` reports breakpoints through a sink callback | n/a | n/a | n/a | Page verified; the rule set and Thai dictionary behaviour are not stated on it (unverified) |
| Core Text | `CTLineGetOffsetForStringIndex(line, index, CGFloat* secondaryOffset)` (signature from a mirror of Apple's header, `gnustep/libs-opal` `CTLine.h`) | Not researched | Not researched | Not researched | Signature: search result, third-party copy. Apple's page did not render. The meaning of `secondaryOffset` is unverified; it is commonly associated with bidi caret positions, which I did not confirm |
| NSTextInputClient (AppKit) | n/a | n/a | n/a | `firstRect(forCharacterRange:actualRange:)`. Screen coordinates, from memory | Unverified: Apple page did not render |
| Android `android.text.Layout` | `getPrimaryHorizontal(offset)`: insertion position in the paragraph direction. `getSecondaryHorizontal(offset)`: position in the other direction | `getOffsetForHorizontal(line, horiz)`: offset on the line whose position is closest to `horiz` | `getSelectionPath(start, end, dest)` and `getCursorPath(point, dest, editingBuffer)` fill a `Path` | n/a (see InputConnection) | Verified (developer.android.com reference) |
| Android `InputConnection` | n/a | n/a | n/a | `setComposingText(text, newCursorPosition)`: a position > 0 is relative to the end of the text, <= 0 relative to the start. `setComposingRegion(start, end)`: indices are clipped; an empty region finishes composition. `getTextBeforeCursor(n, flags)` | Verified (developer.android.com reference) |
| Android text shaping | n/a | n/a | n/a | Minikin shapes with HarfBuzz; Java-side code handles paragraph and bidi segmentation | Search summary (Levien 2020 essay; AOSP pie-qpr1 `Layout.cpp`). Current AOSP not checked |
| Android `android.graphics.text.LineBreaker` | `computeLineBreaks(MeasuredText, ParagraphConstraints, lineNumber)` for one paragraph; strategies simple, balanced, high quality | n/a | n/a | n/a | Verified for the methods and strategies. API level 29 from an earlier pass; not shown on the page fetched in this pass |
| Android NDK `AFontMatcher_match` | Font selection, not layout: `(matcher, familyName, UTF-16 text, length, runLengthOut)` | n/a | n/a | n/a | Verified: API 29; returns a non-null font even when none can render the text (a tofu font). developer.android.com/ndk/reference/group/font |
| Pango (Linux, measured) | `pango_layout_index_to_pos` | `pango_layout_xy_to_index` with `trailing` | `pango_layout_line_get_x_ranges` | n/a | `xy_to_index` contract verified on docs.gtk.org; the observed past-end behaviour contradicts it (section 8.6) |
| UAX #9 and UAX #14 (standards) | n/a | n/a | n/a | n/a | Earlier pass: UAX #9 section 3.4 (rule L2) and UAX #14 section 5.1 (SA class). The UAX #14 page was read partially (its first 100 000 characters) |
| UTS #51 (emoji) | n/a | n/a | n/a | n/a | Section 2.5: a ZWJ sequence is shown as a single glyph when the platform has it, otherwise as the component emoji. Section 2.2: support varies by platform. Verified |

Costs of the native APIs (time per layout, memory per layout, cache behaviour)
were not verified for any platform, so they are not in the table. They are
listed in section 7.

## 7. What was not measured, and why

- Presentation, vsync and idle power: these need a real display, and this run is
  headless by rule (DISPLAY and WAYLAND_DISPLAY unset). Follow-up: run the same label batch and the same
  paragraphs through a window owned by a test harness on a machine with a
  display, measuring frame time and power at idle. Not run here.
- Windows, macOS, iOS and Android layout speed and output: no such machines here.
  Only research (section 6). The DirectWrite and Core Text costs are unknown.
- COLR v1 colour fonts: no such font on this machine. Only CBDT (bitmap colour)
  was checked, through FreeType (section 8.7).
- IME composition behaviour and latency: belongs to S4. Only the platform API
  shapes were researched.
- Full UAX #14 and UAX #9 conformance (BreakTest.txt, BidiCharacterTest.txt):
  not run. Only the corpus above was tested.
- Thai correctness: no reference segmentation was available. The comparison
  shows a difference, not which side is right (section 8.4).
- Cold start, font loading and first-layout time: not measured. The benchmarks
  reuse the loaded font chain (ours) or the default font map (Pango).
- Caching strategies: the prototype has no shape cache and no buffer reuse. The
  numbers are for a naive implementation.
- CPU frequency control: the CPU runs under a scaling governor (58% of max at
  sample time). Frequencies were not pinned.
- ICU data size after filtering: not measured. The data file was measured
  unfiltered (section 8.4).

## 8. Measurements

### 8.1 Clean build from a fresh folder

Command: `cmake --build build/scratch-s2/clean-check -j 2` (through the cap),
after `cmake -S spikes/s2-text -B build/scratch-s2/clean-check ...` and the
Conan install from section 5. Raw logs: `results/clean-configure.log`,
`results/clean-build.log`.

```
-- Configuring done (0.8s)
-- Generating done (0.0s)
-- Build files have been written to: .../build/scratch-s2/clean-check
build exit=0
[7/7] Linking CXX executable s2-pango
```

Warnings in the build log: 0. Binary sizes: `s2-ours` 5985496 bytes and
`s2-pango` 409464 bytes, identical to the measured build.

### 8.2 Self-check of the prototype

`$CAP .../s2-ours selfcheck spikes/s2-text/corpus/*.txt` (also run on the clean
binary):

```
selfcheck	checks=1957	failures=0
```

Checks: lines start at 0, end at the text end and are contiguous; cells are
ordered and non-negative; `visibleEnd` is inside the line; a hit test returns a
byte inside the line.

### 8.3 Raster check (FreeType)

`s2-ours raster` (`results/raster.tsv`):

```
face	5	Noto Color Emoji	has_color=1	fixed_sizes=1	COLR=0	CBDT=1	scale=16384
advance_a_px	9.8125	(DejaVu Sans advance 1255/2048 em at 16 px = 9.8047; FreeType 26.6 rounding gives 1/64 px steps)
emoji_1F468	pixel_mode=7	width=136	rows=128	bitmap_left=0	bitmap_top=101
```

FreeType renders the CBDT colour bitmap (BGRA, pixel mode 7). DejaVu Sans 'a' is
9.8047 px exactly; FreeType's 26.6 value is 9.8125, which is why the prototype
uses HarfBuzz advances.

### 8.4 Comparison with Pango (corpus)

`compare.py` output, per corpus file and width (`results/compare.txt`). Columns:
lines ours/pango; breaks equal; cells ours/pango; cells compared; cell edges
differing by more than 0.01 px; largest difference in px; hit keys; hit
mismatches; selection mismatches.

```
corpus          width  lines   breaks  cells    common  cell_x  max_dx   hits  hit_x  sel_x
01-en.txt       120    12/12   True    156/156  156     2       5.039    144   1      0
01-en.txt       240    7/7     True    156/156  156     2       5.039    84    0      0
01-en.txt       480    4/4     True    156/156  156     2       5.039    48    1      0
02-ar-numbers   120    8/8     True    121/121  121     30      9.547    96    9      1
02-ar-numbers   240    4/4     True    121/121  121     7       9.546    48    4      0
02-ar-numbers   480    2/2     True    121/121  121     5       9.547    24    0      0
03-he.txt       120    7/7     True    93/93    93      20      5.086    84    2      0
03-he.txt       240    4/4     True    93/93    93      3       5.086    48    0      0
03-he.txt       480    2/2     True    93/93    93      1       5.086    24    0      0
04-hi.txt       120    5/5     True    56/56    56      16      9.280    60    1      0
04-hi.txt       240    3/3     True    56/56    56      27      9.280    36    1      1
04-hi.txt       480    2/2     True    56/56    56      42      7.557    24    2      1
05-th.txt       120    7/7     False   78/78    78      20      74.272   84    49     0
05-th.txt       240    3/3     True    78/78    78      2       6.497    36    10     0
05-th.txt       480    2/2     True    78/78    78      2       6.497    24    6      0
06-zh.txt       120    8/8     True    50/50    50      0       0.000    96    36     0
06-zh.txt       240    4/4     True    50/50    50      0       0.000    48    12     0
06-zh.txt       480    2/2     True    50/50    50      0       0.000    24    3      0
07-emoji-zwj    120    7/11    False   74/74    74      26      115.796  132   127    9
07-emoji-zwj    240    4/6     False   74/74    74      58      146.008  72    67     5
07-emoji-zwj    480    2/3     False   74/74    74      66      376.537  36    31     3
08-combining    120    9/9     True    90/90    90      2       6.497    108   1      0
08-combining    240    4/4     True    90/90    90      2       6.496    48    0      0
08-combining    480    2/2     True    90/90    90      2       6.496    24    0      0
09-mixed-bidi  120    12/12   True    128/128  128     5       5.086    144   14     0
09-mixed-bidi  240    5/5     True    128/128  128     0       0.000    60    0      0
09-mixed-bidi  480    3/3     True    128/128  128     0       0.000    36    0      0

TOTAL  break_mismatch_paragraph_widths=4  cells_common=2538  cell_mismatch=342  hits=1692  hit_mismatch=377  sel_mismatch=20
```

Line-break differences (raw `BREAK` lines from `compare.txt`):

```
BREAK 05-th.txt w=120.0: ours=[(0, 45), (45, 102), (102, 151), (151, 193), (193, 235), (235, 292), (292, 304)] pango=[(0, 45), (45, 102), (102, 151), (151, 193), (193, 226), (226, 274), (274, 304)]
BREAK 07-emoji-zwj.txt w=120.0: ours=[(0, 36), (36, 49), (49, 69), (69, 86), (86, 111), (111, 126), (126, 133)] pango=[(0, 8), (8, 34), (34, 36), (36, 49), (49, 65), (65, 77), (77, 86), (86, 97), (97, 111), (111, 126), (126, 133)]
```

Interpretation, per corpus:

- English, Arabic, Hebrew, Hindi, combining marks, mixed bidi: line breaks equal
  at every width. Cell differences are ligature splits in English and Arabic
  (section 8.5); the rest of the cell differences in these paragraphs were not
  diagnosed.
- Thai (05, width 120): the break after byte 235 (ours) and after byte 226
  (Pango) differ in the fourth line. UAX #14 gives no break opportunities
  inside Thai text (SA resolves to AL, and LB28 joins AL to AL), so the
  decision is made by a dictionary. Ours uses ICU's dictionary-based break
  iterator. Pango uses libthai. Neither segmentation was checked against a
  reference, so this comparison does not say which one is right.
- Emoji ZWJ (07): Pango breaks the paragraph into more lines (11 vs 7, 6 vs 4,
  3 vs 2) because it measures the family sequence as 135.7 px wide, where ours
  measures 19.9 px (the grapheme at bytes 8 to 32, at width 480). UTS #51 section 2.5 says the
  sequence is one glyph where the platform has it. The prototype does that, and
  the font has the sequence. Pango splits the sequence into several glyphs. The
  cause was not isolated. A likely cause is fontconfig assigning the joiner to a
  different face than the emoji, which would break the run, but that was not
  tested.

### 8.5 Carets and cell positions

Caret edges differ in 342 cells. By paragraph (all widths): emoji ZWJ 150, Hindi
85, Arabic 42, Hebrew 24, Thai 24, English 6, combining marks 6, mixed bidi 5,
Chinese 0. Ligature splits explain the English and Arabic cases below. The emoji
cases are the sequence width difference in section 8.4. The Hindi, Hebrew, Thai
and combining-mark cases were not diagnosed.

Example, 01-en.txt at width 120, bytes 62 and 63 (the "fi" ligature):

```
CELL 01-en.txt w=120.0 byte=62: ours=(39.031,49.109) pango=(39.031,44.070)
CELL 01-en.txt w=120.0 byte=63: ours=(49.109,49.109) pango=(44.070,49.109)
```

The prototype gives the whole ligature advance to the first character. Pango
splits it between the components. The prototype does not read ligature caret
positions from the font (GDEF, via `hb_ot_layout_get_ligature_carets`). Only the
split rule was observed, not the rule Pango uses when the font has no carets, so
that point is open.

Arabic (02, width 120) has the same pattern at the lam-alef ligatures (bytes 49
and 51). It also has a run of cells, bytes 107 to 141, where both edges are
about 4.75 px apart in the two engines. That shift was not diagnosed.

Hindi (04) has 16 to 42 differing cells per width. Example at width 120: the
cell at byte 225 (DEVANAGARI LETTER SA) is 0 to 10.816 px in both engines. The
cell differences near it, at bytes 237 and later, were not diagnosed.

### 8.6 Hit tests

377 of 1692 hit results differ. They fall into three groups.

Past the end of a line. Chinese (06, width 120, line 0). Line 0 holds seven
characters, about 112 px wide (inferred from the hit results; the line width was
not printed). For x = 150, 200, 300, 400 and 500:

```
HIT: ours=21 (end of the line)   pango=18 (leading edge of the last character)
```

Pango's documentation for `pango_layout_xy_to_index` says: "X outside the box:
then the start or the end of the line is chosen"
(https://docs.gtk.org/Pango/method.Layout.xy_to_index.html). The observed index is
neither. The driver applies `trailing` correctly (`main-pango.cc`, lines
117 to 118), so the value comes from Pango. The prototype returns the nearest
edge, which matches the DirectWrite contract for points outside the text
(`isInside` false, nearest edge). This is a Pango deviation, not a layout error.

Within a grapheme. Hindi (04, width 120, line 4), x = 10. The grapheme at byte
225 spans 0 to 10.816 px in both engines. Its midpoint is 5.4 px, so x = 10 is on
the trailing side. The prototype returns 231 (trailing edge). Pango returns 225
(leading edge). Pango's trailing rule for this grapheme was not diagnosed.

Grapheme convention. Hit results are grapheme boundaries in the prototype (the
caret rule the brief asked for). Pango's `xy_to_index` returns a character index,
so a hit can land between the code points of one grapheme. Some of the 377
differences are this convention. The share of each cause was not counted.

### 8.7 Emoji and colour glyphs

Only CBDT colour bitmaps were checked (section 8.3). COLR v1 colour fonts were
not tested: no such font is installed. The corpus emoji rendered through the
CBDT font on both sides, so the glyph choice matches for single emoji. The
ZWJ difference in section 8.4 is about sequence shaping.

### 8.8 Selection rectangles

20 selection results differ. Examples (`compare.txt`):

```
SEL 02-ar-numbers.txt w=120.0 line=4 range=(107,143): ours=[(5.086, 124.75)] pango=[(0.336, 120.0)]
SEL 04-hi.txt w=240.0 line=0 range=(97,101): ours=[(219.088, 225.152)] pango=[(220.812, 226.876)]
```

Causes seen: Pango returns zero-width rectangles for some ranges, and the shared
`mergeRects` in `common.cc` drops rectangles narrower than 0.005 px on both sides.
Trailing hanging whitespace is zero-width and is excluded from selection and from
caret positions beyond the visible end. The Arabic and Hindi cases sit inside the
cell differences in section 8.5; the cause of each was not isolated.

### 8.9 Layout time per paragraph

`bench-para`, 240 px, 300 iterations per repeat, 7 repeats per run, 3 rounds. Times
are microseconds per paragraph layout (median over 21 samples; min and max in
brackets). Source: `results/bench-summary.txt` and the per-round files.

| Paragraph | Prototype | Pango | Pango / prototype |
|---|---|---|---|
| 01-en | 47.1 (41.5 to 80.3) | 346.5 (319.3 to 435.3) | 7.36 |
| 02-ar-numbers | 51.6 (43.1 to 61.8) | 281.4 (248.3 to 472.4) | 5.45 |
| 03-he | 34.2 (31.6 to 44.0) | 172.3 (157.1 to 245.3) | 5.04 |
| 04-hi | 75.3 (68.4 to 96.0) | 257.0 (239.0 to 315.0) | 3.42 |
| 05-th | 59.9 (54.0 to 102.1) | 211.0 (193.0 to 259.6) | 3.52 |
| 06-zh | 31.9 (30.2 to 34.0) | 104.0 (97.4 to 141.5) | 3.26 |
| 07-emoji-zwj | 49.0 (44.9 to 65.6) | 186.0 (171.1 to 218.9) | 3.80 |
| 08-combining | 51.1 (46.0 to 58.6) | 205.8 (189.4 to 251.6) | 4.03 |
| 09-mixed-bidi | 49.7 (45.7 to 88.0) | 297.3 (272.4 to 450.7) | 5.98 |

Caveat from section 4.5: the Pango loop also builds a layout and runs a grapheme
pass per iteration, so this is what a per-paragraph caller pays, not the cost of
Pango's shaping alone.

### 8.10 Layout time per 10,000 labels

`bench-labels 7` (ours and Pango) and `bench-labels 7 reuse` (Pango), 3 rounds at
180 px. Times are milliseconds per 10,000 labels. Median over 21 samples,
microseconds per label derived from the median.

| Variant | Median ms per 10k | Min | Max | Median us per label | Round medians (r1, r2, r3) |
|---|---|---|---|---|---|
| Prototype | 309.9 | 242.8 | 516.7 | 30.99 | 280.5, 298.5, 407.5 |
| Pango (layout per label) | 660.9 | 506.3 | 1156.0 | 66.09 | 531.7, 660.9, 780.3 |
| Pango (reuse one layout) | 620.0 | 503.7 | 965.6 | 62.00 | 588.3, 894.4, 554.3 |

The ratio Pango over prototype is about 2.1 on the pooled medians and between 1.9
and 2.2 in each round. Round 3 was the slowest round for the prototype and for
Pango; for Pango reuse, round 2 was the slowest. The spread is consistent with the
shared load (section 3).

### 8.11 Memory

Peak RSS (`ru_maxrss`, KB), sampled before and after the label loop, 3 rounds.

| Variant | Before (r1, r2, r3) | After (r1, r2, r3) | Growth (r1, r2, r3) |
|---|---|---|---|
| Prototype | 9600, 8872, 9236 | 13888, 12696, 13048 | 4288, 3824, 3812 |
| Pango (layout per label) | 14608, 14728, 14940 | 21392, 21572, 21944 | 6784, 6844, 7004 |
| Pango (reuse one layout) | 14900, 14748, 14724 | 21860, 21568, 21360 | 6960, 6820, 6636 |

"Before" includes the process and loaded libraries. The growth column is the
extra peak during the label loop. The prototype grows by about 3.8 to 4.3 MB and
Pango by about 6.6 to 7.0 MB.

### 8.12 Binary and library size

Prototype (`results/sizes-raw.txt`, `results/size-breakdown.txt`):

- `s2-ours` unstripped 5,985,496 bytes; stripped 5,419,576 bytes.
- `size -A` of the stripped binary: `.text` 3,667,299; `.rodata` 1,115,282;
  `.data.rel.ro` 78,328; total 5,421,310.
- Conan static archives (linked code is a subset of these): libicuuc.a
  5,240,960; libicui18n.a 11,053,470; libharfbuzz.a 3,758,658; libfreetype.a
  1,301,272; libutf8proc.a 360,396. libicudata.a is a 1,268-byte stub: ICU data
  is a separate file.
- ICU data, `icudt78l.dat`: 33,107,248 bytes. It is loaded at runtime from the
  folder in `ICU_DATA`. Shipping it is a requirement of this design. Filtering
  it down to the break iterators and locales in use was not measured. Shipping it
  is required by ICU as configured here.

Pango (`results/pango-closure.txt`):

- `s2-pango` unstripped 409,464 bytes; stripped 400,208 bytes.
- Shared-library closure (ldd, excluding libc, libm, libstdc++, libgcc, ld-linux,
  libdl, libpthread and librt): 15,204,352 bytes. Largest entries: libgio-2.0
  1,969,504; libharfbuzz.so 1,507,472; libglib-2.0 1,457,576; libsystemd 1,345,056;
  libX11 1,378,688; libcairo 1,342,184.

These are not like for like. The Pango closure is already present on a Linux
desktop. On Windows, macOS and Android the native stacks are part of the OS, so
the cost of native layout is zero extra bytes. The cost of the prototype is the
bundled code plus the ICU data.

### 8.13 Cross-checks

- Self-check: 1957 checks, 0 failures (section 8.2).
- Clean build: 0 warnings, identical binary sizes (section 8.1).
- Corpus checksums are in section 5.

## 9. Judgment calls

- Prototype bidi and line breaking use ICU (`ubidi`, `ubrk`), not SheenBidi or
  libunibreak. SheenBidi is absent from Conan Center and libunibreak is only
  available as a system package (section 10). ICU also supplies script data
  (`uscript_getScript`), so one Unicode engine covers the three jobs.
- HarfBuzz native font functions are used instead of hb-ft, so advances are not
  quantized to 1/64 px.
- Hit tests return grapheme boundaries (the caret convention the brief asked for),
  not code point indices.
- Trailing hanging whitespace has zero width and is excluded from selection, to
  match Pango's observed behaviour. This is a choice of convention, not a rule
  from the standard.
- Pango's layout is used through pangocairo because the brief named Pango on
  Linux. Rasterization is not part of the comparison.
- The benchmark loop counts were chosen for runtime on a shared machine: 7
  repeats, 3 rounds, 300 iterations for paragraphs, 10,000 labels. The results are
  noisy (section 3).
- ADR number: the brief names 0010. The proposal's Appendix C lists 0010 for
  "Un solo camino de ejecucion (S3)" and 0016 for the text stack result of S2. I
  kept 0010 as the brief says. The owner should decide the numbering.
- Repository gates: the spike lives under `spikes/`, which is outside the roots
  the layout gate allows (`tools/gates/layout-gate.cc`, `ALLOWED_ROOTS`). The spike
  also calls `std::printf`, and `printf` is in the banned-identifier list
  (`tools/gates/banned-gate.cc`). The gates were not run, because they need the
  root build. If this branch is gated,
  the spike will be flagged. The spike is archived and not merged, as the brief
  requires.
- Conan writes `spikes/s2-text/CMakeUserPresets.json` in the source folder. It is
  git-ignored (`.gitignore:2`) and not committed.

## 10. Packaging notes

- Conan Center has harfbuzz 15.0.0 and 15.2.0 but not 15.1.0 (the system version).
  The spike pins 15.0.0.
- fribidi 1.0.13 is on Conan Center but is LGPL. This is a reason not to use it
  in a MIT project (section 11).
- SheenBidi and libunibreak are not on Conan Center. Using them would mean a
  system or vendored dependency.

## 11. Licences of the candidate components

Checked in this pass:

| Component | Licence | Source |
|---|---|---|
| HarfBuzz | "Old MIT" (MIT-style) | https://github.com/harfbuzz/harfbuzz/blob/main/COPYING |
| ICU4C | Unicode license agreement (LICENSE of release 72-1 read; 78.x not re-read). Includes cjdict under a BSD licence | https://github.com/unicode-org/icu/blob/release-72-1/icu4c/LICENSE |
| FreeType | FreeType License (BSD-like, with attribution) or GPLv2, a choice of two | https://freetype.org/license.html |
| utf8proc | MIT "expat" (Unicode data under a similar Unicode licence) | https://github.com/JuliaStrings/utf8proc |
| SheenBidi | Apache-2.0 | https://github.com/Tehreer/SheenBidi |
| libunibreak | zlib/libpng | https://github.com/adah1972/libunibreak |
| fribidi | LGPL-2.1 or later | https://github.com/fribidi/fribidi |

Pango's licence was not checked. It is used here only as a system comparison
binary and is not shipped.

## 12. What remains open

1. GDEF ligature caret positions (section 8.5). The largest source of caret
   differences.
2. The Arabic shift of about 4.75 px (section 8.5) and the Hindi cell differences
   (section 8.5). Not diagnosed.
3. Thai segmentation: which dictionary, and a reference to check it against
   (section 8.4).
4. Emoji ZWJ: the mechanism behind Pango's split was not isolated (section 8.4).
5. Pango's past-end hit result (section 8.6), and the convention for hits within a
   grapheme.
6. COLR v1 emoji, which were not tested (section 8.7).
7. ICU data filtering (size, section 8.12).
8. Core Text caret semantics, including `secondaryOffset`, and the NSTextInputClient
   rectangle (section 6). Both need a readable Apple reference.
9. UAX #14 and UAX #9 conformance test files.
10. Measurements on Windows, macOS and Android, and display-dependent
    measurements (section 7).

## 13. Recommendation

Summary of ADR 0010 (Proposed). Own paragraph layout on HarfBuzz for shaping and
ICU for bidi and line breaking, with utf8proc for graphemes and FreeType for
rasterization. Font fallback candidates and IME rectangles come from each
platform. Native layout is not used to lay out nacar text. Ligature carets,
the Thai policy and the hit-test convention must be settled before S3 and S4
rely on them. The full decision, consequences and sources are in
`docs/decisions/0010-paragraph-layout.md`.
