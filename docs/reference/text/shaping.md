# nacar::text shaping and glyph rasterization

Module `text`: `src/text/{font-face,shape-run,rasterize-glyph,font-errors}.{hxx,cc}`.
It is private for now. Its headers are included with quotes from the `src/`
root, and there is no public header yet. The module loads a font face from
memory, shapes one run of text with HarfBuzz, and rasterizes one glyph to an
8-bit coverage bitmap with FreeType. Line breaking, bidi and paragraph layout
are outside it.

## Libraries

| Library | Version | License used | Source |
|---|---|---|---|
| HarfBuzz | 15.0.0 | MIT (`Old MIT`) | https://github.com/harfbuzz/harfbuzz |
| FreeType | 2.15.0 | FreeType License (FTL) | https://gitlab.freedesktop.org/freetype/freetype |

Both come from Conan Center, pinned in `conanfile.py`. HarfBuzz is built with
its native OpenType font functions, not `hb-ft`. The options turn off what the
text module does not use: HarfBuzz without FreeType, GLib, ICU, subset, PNG and
zlib; FreeType without Brotli, bzip2, PNG and zlib. FreeType is used under the
FTL, and the GPL option is not taken.

## Font faces

`FontFace::load(std::span<const std::byte> bytes, const fonts::FontFile& file)`
returns `Result<FontFace>`. `file.faceIndex` selects the face, `file.namedInstance`
the named instance and `file.axes` the axis values. `file.path` is not read here;
the caller opened the bytes. The design is in [ADR 0036](../../decisions/0036-variable-system-fonts.md).

- The bytes are not copied. The caller keeps them alive while the face lives.
  Pointer conversions from `std::byte` to the `char` and `FT_Byte` that
  HarfBuzz and FreeType take use `std::bit_cast`; the scoped exclusion for that
  check is recorded in [ADR 0001](../../decisions/0001-clang-tidy-baseline.md).
- Each `FontFace` owns its FreeType library, FreeType face and HarfBuzz font.
  There is no global state.
- A `FontFace` is move-only. It is not thread-safe, because FreeType is not.
  Use it from one thread at a time.
- `file.faceIndex` selects a face in a collection. A plain font has one face, index 0.

Variations. The named instance is applied first, with `FT_Set_Named_Instance`
and `hb_font_set_var_named_instance`. Each axis value then sets its axis in the
coordinates that FreeType and HarfBuzz share, through `FT_Set_Var_Design_Coordinates`
and `hb_font_set_variations`. A value outside the axis range is clamped to it. Other
axes keep the instance's values. When no named instance is set, a request fills the
axes that no value sets: `wght` from `requestedWeight`, and `ital` or `slnt` from
`requestedSlant` (ADR 0036, decision 7). The rules that reject a value are listed below.

Load errors: `font.empty-data`, `font.data-too-large` (more than `INT32_MAX`
bytes), `font.not-a-font` (HarfBuzz or FreeType cannot read the data),
`font.face-index-out-of-range`, `font.library-init-failed`,
`font.named-instance-out-of-range` (the instance is above the font's named instance
count, or the font has no `fvar` table and the instance is not 0),
`font.too-many-axes` (more than 16 axis values), `font.invalid-axis-value` (NaN or
infinity), `font.unknown-axis` (a tag that the `fvar` table does not declare, or an
axis value on a font with no variations), `font.duplicate-axis` (a tag given twice)
and `font.variation-failed` (FreeType rejects the instance or the coordinates).

`metrics()` returns `FontMetrics{unitsPerEm, ascender, descender, lineGap,
glyphCount}` in font units. `ascender` and `descender` are FreeType's values
(the descender is negative). `lineGap` is `height - (ascender - descender)`.

## Sizes

A size is `double sizePx`. It is converted to 26.6 fixed point:
`scaled = sizePx * 64`, which must be finite, at least 1 and at most
`4096 * 64`. The value is rounded to an integer. Anything else is
`font.invalid-size`. Positions and advances are `int32` values in 1/64 px.

## Shaping

`shapeRun(ShapeRunParams)` shapes one run and returns
`Result<std::vector<ShapedGlyph>>`. Parameters:

- `text`: UTF-8. Invalid UTF-8 returns the base `text_errors::INVALID_UTF8`.
  More than `INT32_MAX` bytes is `font.text-too-long`. Empty text returns an
  empty vector.
- `direction`: `ltr` or `rtl`.
- `script`: an ISO 15924 tag of four letters, first uppercase and the rest
  lowercase (`Latn`, `Arab`, `Hebr`). Anything else is `font.invalid-script`.
- `language`: a BCP 47 tag such as `en` or `ar-EG`, with subtags of 1 to 8
  ASCII letters or digits. Empty means no language. Anything else is
  `font.invalid-language`.
- `features`: OpenType tags of four printable ASCII characters, each with a
  value. They apply to the whole run. A bad tag is `font.invalid-feature`.
  Pass `{"liga", 0}` to turn ligatures off.

Each `ShapedGlyph` has `glyphId`, `cluster` (the UTF-8 byte offset where its
cluster starts, at HarfBuzz's default cluster level), and `xAdvance`, `yAdvance`,
`xOffset`, `yOffset` in 1/64 px. Kerning, ligatures and mark positioning come
from the font's GSUB and GPOS tables, with HarfBuzz defaults for the script and
language.

Output is in visual order from left to right, for `rtl` runs too. The cluster
values of an RTL run therefore descend.

## Rasterizing

`rasterizeGlyph(RasterizeGlyphParams, GlyphBitmap&)` renders one glyph id at
`sizePx` into a bitmap the caller owns. FreeType uses `FT_LOAD_DEFAULT |
FT_LOAD_NO_BITMAP` (hinting on, embedded bitmap strikes ignored so every size takes
the outline path), 72 dpi so that a pixel is a point, and `FT_RENDER_MODE_NORMAL`.
The bitmap is `GlyphBitmap{width, height, bearingX, bearingY, pitch, bytes}`:

- `bytes` is A8 coverage, rows stored top first, with `pitch == width`. Its
  capacity is kept across calls, so a reused bitmap allocates only when a larger glyph
  appears; the glyph cache keeps one for this.
- `bearingX` and `bearingY` are FreeType's `bitmap_left` and `bitmap_top` in
  whole pixels. `bearingY` is the height of the top row above the baseline.
- A space glyph gives an empty bitmap.
- `subpixelX` (0 to 3, default 0) moves the outline right by `subpixelX / 4` px
  with `FT_Outline_Translate` before rendering, so the quarter-pixel phase is
  part of the coverage and not a bearing. The glyph cache keys entries by this
  value, so one glyph at four phases is four bitmaps. The test font has no
  embedded bitmap tables, so the golden checksums are unchanged by
  `FT_LOAD_NO_BITMAP`.

Errors: a glyph id at or past `glyphCount` is `font.unknown-glyph`. A glyph
whose outline fails to load or render is `font.rasterize-failed`. A `subpixelX`
above 3 is `font.invalid-subpixel`.

## Test font

`tests/data/fonts/nacar-test-sans.ttf` is 73,976 bytes with 428 glyphs and
2048 units per em. It is a subset of DejaVu Sans made with fontTools
`pyftsubset`. The subset covers U+0020 to U+007E, U+00A0 to U+00FF, the
combining marks U+0300 to U+036F, Hebrew U+0590 to U+05FF, U+2013 to U+2014,
U+2018 to U+201D and U+2026, and keeps all layout features.

The Bitstream Vera license does not let a modified font use the names Bitstream
or Vera. The name records (IDs 1, 2, 3, 4, 6, 16 and 17) therefore read
`NacarTestSans`. The copyright and license records are kept. The license text is
in `tests/data/fonts/DejaVu-LICENSE.txt`.

The expected values come from outside the code under test:

- `tests/unit/text-shape-golden-test.cc` compares glyph ids, clusters and
  advances with `hb-shape` 15.0.0, built from the HarfBuzz source with the same
  font and size.
- `RASTER_CASES` in `tests/unit/text-rasterize-glyph-test.cc` gives metrics and
  FNV-1a 64 checksums over the tight rows, from a FreeType 2.15.0 reference
  program. The generator programs are scratch files and are not committed.

## Fuzzing

`text-font-load` (`tests/fuzz/text-font-load-fuzz.cc`) takes the first byte
as a face index from 0 to 2 and the rest as the font. On success it rasterizes
up to 16 glyphs and the last glyph, and shapes a sample text in both
directions. Errors outside the expected sets abort the run. The seeds are in
`tests/fuzz/corpus/text-font-load/`.
