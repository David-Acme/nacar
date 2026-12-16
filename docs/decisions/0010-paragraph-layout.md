# 0010. Paragraph layout: own pipeline on HarfBuzz, FreeType, SheenBidi and libunibreak, native fonts and IME

Status: Accepted, 2026-12-15 (owner). Result of spike S2
(`docs/spikes/s2-text.md`). Numbering: the proposal's Appendix C lists 0010 for
another decision and 0016 for the text stack; this record keeps 0010 as the brief
asks (see the spike report, section 9).

## Context

Proposal section 14 asks whether nacar lays out text paragraphs itself or uses
each platform's layout: DirectWrite on Windows, Core Text on Apple platforms,
Pango on Linux, Android's Minikin through the NDK. The choice decides caret
positions, hit testing, selection rectangles and IME composition ranges on every
platform, so it is made once.

Spike S2 built a prototype on HarfBuzz 15.0.0, ICU 78.2, FreeType 2.15.0 and
utf8proc 2.12.0 (Conan Center), and compared it with Pango 1.58.2 on Linux over
a corpus of nine paragraphs (English, Arabic with numbers, Hebrew, Hindi, Thai,
Chinese, emoji ZWJ sequences, combining marks, mixed bidi), at three widths.
Results on the measurement machine (AMD Ryzen 7 5825U, Linux, shared load):

- Speed: the prototype lays out a paragraph 3.3x to 7.4x faster than Pango, and
  a batch of 10,000 labels about 2.1x faster. Peak memory grows about 4 MB against
  about 7 MB for Pango.
- Line breaks match Pango on 7 of 9 paragraphs at every width. Thai breaks differ
  (dictionary segmentation, ICU against libthai). Emoji ZWJ sequences are one glyph
  in the prototype, as UTS #51 describes; in Pango the family sequence measures
  135.7 px against 19.9 px, and Pango breaks the paragraph into more lines. The
  cause in Pango was not isolated.
- Caret edges differ in 342 of 2538 comparable cells. The prototype does not yet
  read ligature carets from the font, so ligature splits are wrong. Some Hindi
  and Arabic cells differ for causes not yet found.
- Hit tests differ in 377 of 1692 cases. One Pango result (a point past the end
  of a line) contradicts Pango's own documentation.
- Size: the prototype executable is 5.4 MB stripped and needs ICU's 33 MB data
  file at runtime. Pango's executable is 0.4 MB and uses a 15.2 MB set of shared
  libraries that a Linux desktop already has.

Platform APIs were researched, not run, for Windows, Apple and Android. DirectWrite
exposes caret, hit test and selection through `HitTestTextPosition`,
`HitTestPoint` and `HitTestTextRange`; a point outside the text returns the
nearest edge. TSF `ITfContextView::GetTextExt` gives screen rectangles for IME
placement. Android exposes primary and secondary horizontal positions, offset
lookup and composing-region calls through `Layout` and `InputConnection`. The
Core Text caret API and the AppKit `NSTextInputClient` rectangle could not be
read from Apple's pages, so they are unverified (spike report, section 6).

The libraries of the decision, checked on 2026-12-15 (sources in the last
  section). SheenBidi 3.1.0 is the newest release; its notes say "Updated Unicode
  data to Unicode 18.0.0". Its README claims no UAX #9 revision and no conformance
  test. libunibreak 8.0.1 is the newest release; its NEWS for 8.0 says "Update line
  breaking to conform to Unicode 17.0 (UAX #14 Revision 55)". The libunibreak README
  does not mention a Thai or other dictionary. HarfBuzz 15.2.0 is a shaping engine. Its
  README does not claim bidi reordering or line breaking, and it does not implement
  font hinting. FreeType 2.15.0 was released on 12 October 2026. ICU 79.1 is the
  newest ICU release. The Conan Center pages
  for SheenBidi and libunibreak return not found.

## Decision

Decided by the owner on 2026-12-15: the paragraph layout follows the stack of
proposal section 5.1, layer L3 (HarfBuzz, FreeType, SheenBidi, libunibreak and
nacar's own paragraph layout). ICU is not used for paragraph layout. ADR 0007 is
unchanged and still uses a system ICU for locale formatting. The reason is the
size measured in S2: the S2 prototype, which links ICU, is 5.4 MB stripped and
needs ICU's 33 MB data file. The desktop budget of proposal section 22 for the
hello-world core binary is 4 MB. The pipeline below replaces the ICU pipeline of
the draft.

1. nacar lays out paragraphs itself, on every platform. The pipeline is
   - itemization by script (the script property from HarfBuzz's Unicode functions)
     and by bidi level (SheenBidi, UAX #9);
   - shaping of each run with HarfBuzz (native font functions, not hb-ft);
   - line breaking with libunibreak (UAX #14), greedy fitting, zero-width hanging
     whitespace;
   - visual reordering per line (SheenBidi, UAX #9 rule L2) and right alignment of
     RTL paragraphs;
   - grapheme boundaries with utf8proc; one caret per grapheme boundary, one hit
     test that returns the nearest grapheme boundary, selection rectangles built
     from cells;
   - rasterization of the shaped glyphs with FreeType.
2. Native layout engines (DirectWrite, Core Text, Pango, Minikin) do not lay out
   nacar text. Each platform still supplies three things:
   - font fallback candidates for code points the primary fonts do not cover
     (fontconfig on Linux, the platform's font fallback on Windows and Apple,
     `AFontMatcher_match` on Android). The shaper checks coverage itself;
   - IME placement and composition rectangles through the platform's input API
     (TSF `GetTextExt`, `InputConnection` composing calls on Android, and the
     AppKit text input protocol on Apple, to be verified);
   - system font discovery.
3. Libraries and licences:
   - HarfBuzz (the upstream COPYING file reads "Old MIT"; the proposal and Conan
     Center say MIT), FreeType (the FreeType Licence is chosen), SheenBidi
     (Apache-2.0), libunibreak (zlib/libpng), utf8proc (MIT, with the Unicode data
     licence). Their notices belong in `docs/THIRD-PARTY-NOTICES.md`, which has an
     entry for utf8proc only;
   - not used: ICU (see the reason above; its Unicode License V3 is on the
     allowlist of proposal section 23) and fribidi (LGPL-2.1 or later);
   - SheenBidi and libunibreak are not on Conan Center. The repository will carry
     local Conan recipes for them. The recipes are not part of this record.
4. Conditions, to be met before S3 and S4 rely on the layout model:
   - ligature carets: read GDEF ligature caret positions (HarfBuzz
     `hb_ot_layout_get_ligature_carets`) so that caret positions inside a
     ligature match the font. The corpus comparison is re-run after this change;
   - Thai dictionary segmentation (Open). ICU provided it, and none of the four
     libraries above is documented to have one. The dictionary source is chosen
     against a reference segmentation;
   - hit tests: keep the grapheme-boundary convention, and the nearest edge for
     points outside the line;
   - emoji: keep one glyph per ZWJ sequence when the font has it, and test a
     COLR v1 font, which the spike did not cover;
   - the spike corpus and `tools/compare.py` become the test fixtures for the
     layout module.

## Consequences

Positive:

- One caret, hit-test and selection model on every platform. Cross-platform tests
  check one implementation, not four.
- Speed and memory were measured better than Pango's on the one platform measured,
  with the ICU prototype (see Negative).
- Font fallback and IME are integrated by adapters that query the layout model, so
  the platform layout engines carry no state.

Negative:

- nacar owns bidi, line-breaking and ligature-caret correctness. The conditions in
  the Decision (item 4) must be closed before the layout module is used for
  editing.
- The S2 corpus results (line breaks, caret and hit-test counts, speed and memory)
  were measured with ICU's bidi and line breaking. They do not describe the stack
  of this decision until they are measured again with SheenBidi and libunibreak.
  The size of the new stack was measured on 2026-12-16 (see "Pins and measured
  size" below).
- The prototype is about 1,100 lines of C++ (excluding the comparison tools).
  Productizing it needs the conditions above, and it does not yet cover every
  script in the proposal.
- The measurements are Linux only. Windows, Apple and Android costs are unknown
  and rely on platform research. A timing run on each platform is a precondition
  for the final decision.
- Display-dependent measurements (presentation, vsync, idle power) were not run
  (headless rule). They need a follow-up on a machine with a display.

Neutral:

- Native IME and accessibility adapters are still needed on each platform. This
  ADR does not remove them.
- If the ligature, Thai or emoji gaps prove too costly, the alternative is native
  layout per platform, with the caret and selection semantics mapped at each
  adapter. The spike report lists the API differences that such a mapping would
  have to bridge.

## Pins and measured size (2026-12-16)

- Pinned: SheenBidi 3.1.0 (Apache-2.0, release tarball SHA-256
  `623545ee563622f60e87a8bdb9c4ae708d979416dcaad10d497ac06c5cd5dac1`) and
  libunibreak 8.0.1 (Zlib, release tarball SHA-256
  `96e9074daf1f45ae9ddf461b5a9801991a6fe8b2025ea786486e0e023c34a2c5`). Both are
  local Conan recipes in `conan/recipes/recipes/`, and their versions are in
  `conanfile.py`.
- Stripped size, same flags for each probe (release, link-time optimization,
  `--gc-sections`): SheenBidi adds about 82 KB, libunibreak about 99 KB, most of it
  its property tables (64 KB BMP table). The whole paragraph module with HarfBuzz,
  FreeType and utf8proc is 3.38 MB stripped, with no ICU and no data file. The S2
  prototype with ICU was 5.42 MB stripped and needed a 33 MB ICU data file.
- Speed on the same CPU model as S2 (AMD Ryzen 7 5825U): a warm relayout of 01-en at
  240 px takes 22.7 us, against 47.1 us for the S2 prototype. The S2 ratio over
  Pango is not re-measured here.
- Details, the measurement protocol and the per-paragraph table are in
  `docs/reference/text/paragraph.md`.

## Sources

Spike report and data: `docs/spikes/s2-text.md`; raw results in
`spikes/s2-text/results/`; prototype in `spikes/s2-text/`.

Platform APIs:

- DirectWrite `IDWriteTextLayout::HitTestPoint`:
  https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextlayout-hittestpoint
- DirectWrite `IDWriteTextLayout::HitTestTextPosition`:
  https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextlayout-hittesttextposition
- DirectWrite `IDWriteTextLayout::HitTestTextRange`:
  https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextlayout-hittesttextrange
- DirectWrite `IDWriteTextAnalyzer::AnalyzeLineBreakpoints`:
  https://learn.microsoft.com/en-us/windows/win32/api/dwrite/nf-dwrite-idwritetextanalyzer-analyzelinebreakpoints
- TSF `ITfContextView::GetTextExt`:
  https://learn.microsoft.com/en-us/windows/win32/api/msctf/nf-msctf-itfcontextview-gettextext
- Core Text `CTLineGetOffsetForStringIndex` (Apple page did not render; signature
  from a mirror of Apple's header): https://developer.apple.com/documentation/coretext/ctlinegetoffsetforstringindex(_:_:_:) and
  https://github.com/gnustep/libs-opal/blob/master/Headers/CoreText/CTLine.h
- AppKit `NSTextInputClient.firstRect(forCharacterRange:actualRange:)` (page did
  not render, unverified): https://developer.apple.com/documentation/appkit/nstextinputclient/firstrect(forcharacterrange:actualrange:)
- Android `android.text.Layout`: https://developer.android.com/reference/android/text/Layout
- Android `android.view.inputmethod.InputConnection`:
  https://developer.android.com/reference/android/view/inputmethod/InputConnection
- Android `android.graphics.text.LineBreaker`:
  https://developer.android.com/reference/android/graphics/text/LineBreaker
- Android NDK font matcher (`AFontMatcher_match`, API 29):
  https://developer.android.com/ndk/reference/group/font
- Pango `pango_layout_xy_to_index`: https://docs.gtk.org/Pango/method.Layout.xy_to_index.html

Standards:

- UTS #51, Unicode Emoji, section 2.5 (ZWJ sequences) and section 2.2 (display):
  https://unicode-org.github.io/unicode-reports/tr51/tr51.html
- UAX #14, Unicode Line Breaking Algorithm, section 5.1 (SA class, LB28):
  https://www.unicode.org/reports/tr14/
- UAX #9, Unicode Bidirectional Algorithm, section 3.4 (rule L2):
  https://www.unicode.org/reports/tr9/

Components and licences (checked on 2026-12-15 unless a date is given):

- Proposal section 5.1 (layer L3), section 22 (binary budget) and section 23
  (licence allowlist), in the owner's research notes (read-only):
  `propuesta-nacar-v2-cpp.md`.
- HarfBuzz COPYING ("Old MIT"): https://github.com/harfbuzz/harfbuzz/blob/main/COPYING
- HarfBuzz NEWS (15.2.0, 20 November 2026): https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/NEWS
- HarfBuzz README (shaping engine; font hinting not implemented):
  https://raw.githubusercontent.com/harfbuzz/harfbuzz/main/README.md
- HarfBuzz on Conan Center (15.2.0, licence MIT): https://conan.io/center/recipes/harfbuzz
- FreeType licences (FreeType Licence and GPLv2): https://freetype.org/license.html
- FreeType 2.15.0, released 12 October 2026: https://freetype.org/index.html
- SheenBidi README (lightweight UBA implementation): https://raw.githubusercontent.com/Tehreer/SheenBidi/master/README.md
- SheenBidi LICENSE (Apache License 2.0): https://raw.githubusercontent.com/Tehreer/SheenBidi/master/LICENSE
- SheenBidi release notes, v3.1.0 (Unicode 18.0.0; the page omits the year) and v3.0.0
  (Unicode 17.0.0): https://github.com/Tehreer/SheenBidi/releases/tag/v3.1.0
- SheenBidi on Conan Center: not found: https://conan.io/center/recipes/sheenbidi
- libunibreak LICENCE (zlib/libpng): https://raw.githubusercontent.com/adah1972/libunibreak/master/LICENCE
- libunibreak README (UAX #14 and UAX #29, Unicode 17.0):
  https://raw.githubusercontent.com/adah1972/libunibreak/master/README.md
- libunibreak NEWS (8.0: UAX #14 Revision 55): https://raw.githubusercontent.com/adah1972/libunibreak/master/NEWS
- libunibreak releases (8.0.1 marked Latest, 16 November; the page omits the year):
  https://github.com/adah1972/libunibreak/releases
- libunibreak size, a distribution build and not a nacar measurement: Arch Linux
  package libunibreak 7.0-1, installed size 157.0 KB: https://archlinux.org/packages/extra/x86_64/libunibreak/
- libunibreak on Conan Center: not found: https://conan.io/center/recipes/libunibreak
- ICU LICENSE (Unicode License V3): https://raw.githubusercontent.com/unicode-org/icu/main/LICENSE
- ICU releases (release-79.1 marked Latest, 22 October; the page omits the year):
  https://github.com/unicode-org/icu/releases
- ICU on Conan Center (79.1, licence Unicode-3.0): https://conan.io/center/recipes/icu
- ICU 78.3 and CLDR 48.2, 31 March 2026: https://blog.unicode.org/2026/03/unicode-icu-783-and-cldr-482-released.html
- ICU dictionary-based break iteration (Thai): https://unicode-org.github.io/icu/userguide/boundaryanalysis/
- ICU4C LICENSE (Unicode license agreement; release 72-1 read):
  https://github.com/unicode-org/icu/blob/release-72-1/icu4c/LICENSE
- utf8proc README (MIT "expat"): https://github.com/JuliaStrings/utf8proc
- fribidi (LGPL-2.1 or later): https://github.com/fribidi/fribidi

Background (from search results, not fetched in full):

- Chromium RenderText overview (HarfBuzz shaping in the UI text path):
  https://chromium.googlesource.com/chromium/src/+/refs/heads/main/docs/ui/text_rendering/render_text_overview.md
- Raph Levien, "Text layout is a loose hierarchy of segmentation" (Minikin uses
  HarfBuzz for shaping): https://raphlinus.github.io/text/2020/10/26/text-layout.html
- AOSP Minikin `Layout.cpp` (pie-qpr1 release, Android 9 era; current AOSP not
  checked): https://android.googlesource.com/platform/frameworks/minikin/+/refs/heads/pie-qpr1-s2-release/libs/minikin/Layout.cpp
