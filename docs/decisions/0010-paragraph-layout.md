# 0010. Paragraph layout: own pipeline on HarfBuzz and ICU, native fonts and IME

Status: proposed, 2026-12-15. Result of spike S2
(`docs/spikes/s2-text.md`). The owner accepts or changes it. Numbering: the
proposal's Appendix C lists 0010 for another decision and 0016 for the text
stack; this draft keeps 0010 as the brief asks (see the spike report, section 9).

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

## Decision

Proposed:

1. nacar lays out paragraphs itself, on every platform. The pipeline is
   - itemization by script and by bidi level (ICU `uscript_getScript`, `ubidi`);
   - shaping of each run with HarfBuzz (native font functions, not hb-ft);
   - line breaking with ICU's UAX #14 iterator (`ubrk`), greedy fitting, zero-width
     hanging whitespace;
   - visual reordering per line (UAX #9 rule L2) and right alignment of RTL
     paragraphs;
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
   - HarfBuzz (Old MIT), ICU (Unicode License; the cjdict data is BSD), FreeType
     (FreeType License or GPLv2; the FreeType License is chosen), utf8proc (MIT);
   - not used: fribidi (LGPL-2.1 or later), libunibreak (zlib), SheenBidi
     (Apache-2.0). ICU covers bidi, line breaking and script data, so one engine
     covers all three;
   - ICU data is shipped with the application and is filtered to the break
     iterators and locales in use. The filter is not yet defined.
4. Conditions, to be met before S3 and S4 rely on the layout model:
   - ligature carets: read GDEF ligature caret positions (HarfBuzz
     `hb_ot_layout_get_ligature_carets`) so that caret positions inside a
     ligature match the font. The corpus comparison is re-run after this change;
   - Thai: choose the dictionary policy (ICU as now, or libthai) against a
     reference segmentation;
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
- Speed and memory measured better than Pango's on the one platform measured.
- Font fallback and IME are integrated by adapters that query the layout model, so
  the platform layout engines carry no state.

Negative:

- nacar owns bidi, line-breaking and ligature-caret correctness. The conditions in
  the Decision (item 4) must be closed before the layout module is used for
  editing.
- ICU's static archives total 16.3 MB (libicuuc.a and libicui18n.a, before
  linking), and its data file is 33 MB before filtering. Shipping and filtering it
  is a build and packaging task. The filter is not defined yet, and the filtered
  size is not measured.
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

Components and licences:

- HarfBuzz COPYING ("Old MIT"): https://github.com/harfbuzz/harfbuzz/blob/main/COPYING
- ICU4C LICENSE (Unicode license agreement; release 72-1 read):
  https://github.com/unicode-org/icu/blob/release-72-1/icu4c/LICENSE
- FreeType licences: https://freetype.org/license.html
- utf8proc README (MIT "expat"): https://github.com/JuliaStrings/utf8proc
- SheenBidi (Apache-2.0): https://github.com/Tehreer/SheenBidi
- libunibreak (zlib/libpng): https://github.com/adah1972/libunibreak
- fribidi (LGPL-2.1 or later): https://github.com/fribidi/fribidi

Background (from search results, not fetched in full):

- Chromium RenderText overview (HarfBuzz shaping in the UI text path):
  https://chromium.googlesource.com/chromium/src/+/refs/heads/main/docs/ui/text_rendering/render_text_overview.md
- Raph Levien, "Text layout is a loose hierarchy of segmentation" (Minikin uses
  HarfBuzz for shaping): https://raphlinus.github.io/text/2020/10/26/text-layout.html
- AOSP Minikin `Layout.cpp` (pie-qpr1 release, Android 9 era; current AOSP not
  checked): https://android.googlesource.com/platform/frameworks/minikin/+/refs/heads/pie-qpr1-s2-release/libs/minikin/Layout.cpp
