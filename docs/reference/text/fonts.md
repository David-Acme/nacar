# nacar::text::fonts system font discovery

Module `text-fonts`: `src/text/fonts/`, namespace `nacar::text::fonts`. It finds
the system UI font, a font by family name, and candidate fonts for code points
that a primary font lacks. It returns file paths and face indexes. It does not
load, shape or rasterize a font; `FontFace` in `src/text/` does that. The module
is private for now.

## API

`FontQuery{family, locale, weight, slant, stretch}`: `weight` is 1 to 1000
(default 400), `stretch` is 50 to 200 (default 100, percent), `slant` is
`Slant::upright`, `italic` or `oblique`. `locale` is a BCP 47 tag or empty.

`FallbackQuery{primaryFamily, locale, codePoints, weight, slant}`: `weight` and `slant` mean what they mean in `FontQuery`, and `codePoints` is 1 to 4096
Unicode scalar values, none a surrogate, none above U+10FFFF.

`FontFile{path, faceIndex, namedInstance, axisCount, axes, requestedWeight, requestedSlant}`: `path` is the font
file as the platform names it. `faceIndex` selects a face inside a collection,
`.ttc` or `.otc`, and is at most `0xFFFF`. `namedInstance` selects a named
instance of a variable font, counted as FreeType and HarfBuzz count it: 0 is the
default instance and `n` is the `n`th named instance in the `fvar` table, from 1.
`axes` holds up to `MAX_FONT_AXES` (16) `FontAxisValue{tag, value}` pairs, where
`tag` is the OpenType tag in big-endian order and `value` is the axis value;
`axisCount` says how many are used. `requestedWeight` (0 for no request) and
`requestedSlant` are the query's weight and slant. `FontFace::load` applies them to
the variable axes that no backend value and no named instance sets. The design is
in [ADR 0036](../../decisions/0036-variable-system-fonts.md).

`FontDiscovery` owns one `FontBackend`:

- `systemUiFont(query, out)` returns the file for the system UI font.
- `findFont(query, out)` returns the file for `query.family`.
- `fallbackFonts(query, out)` returns candidate files, at most 8, best first.

Each call returns `Result<void>`. The errors are in `fonts-errors.hxx`:
`text.backend-unavailable` (the backend could not open), `text.no-match`
(nothing fits; an empty result is never a success), `text.invalid-query`
(validation failed before any lookup) and `text.lookup-failed` (the platform
call failed). On error the caller's `out` is left unchanged.

The codes are `text.*` in namespace `nacar::text_errors`. The module sits under
the `text` area, as `src/render/atlas/` sits under `render` (`render.atlas-full`,
namespace `render_errors`) and `src/text/glyph-cache` does (`text.glyph-cache-full`).
An earlier `fonts.*` prefix named the sub-folder, and no other error code does that.

## Backends

`openPlatformBackend()` picks one backend per platform. Each one is an
implementation of `FontBackend` in its own `fonts-<platform>.cc`.

### Linux: fontconfig, loaded at run time

`fonts-linux.cc` calls `dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL |
RTLD_NODELETE)` and resolves 20 required symbols with `dlsym`. A missing required
symbol is `text.backend-unavailable` and the error names the symbol. One more
symbol, `FcConfigSetDefaultSubstitute`, is resolved optionally: a null result is
not an error (see "Default substitution" below). fontconfig is not
linked, shipped or vendored, so it has no licence record (see
`gates/licenses.md`, "System libraries").

Calls, as declared in the installed `fontconfig/fontconfig.h` (2.18.3):
`FcInitLoadConfigAndFonts`, `FcConfigDestroy`, `FcConfigSubstitute` with `FcMatchPattern`,
`FcDefaultSubstitute`, `FcConfigSetDefaultSubstitute` (optional, see "Default
substitution" below), `FcPatternCreate`, `FcPatternDestroy`,
`FcPatternAddString` (`family`, `lang`), `FcPatternAddInteger` (`weight`,
`slant`, `width`), `FcPatternAddCharSet` (`charset`), `FcPatternGetString`
(`family`, `file`), `FcPatternGetInteger` (`index`), `FcPatternGetCharSet`
(`charset`), `FcCharSetCreate`, `FcCharSetAddChar`, `FcCharSetHasChar`,
`FcCharSetDestroy`, `FcFontMatch`, `FcFontSort` with `trim = 1`,
`FcFontSetDestroy`, `FcWeightFromOpenType`.

The index from `FcPatternGetInteger(index)` packs two numbers, as in Skia and
FreeType: `((instance + 1) << 16) | face`. `fileOf` stores `index & 0xFFFF` in
`faceIndex` and `index >> 16` in `namedInstance`, so a variable font's named
instance is selected without a separate query. The backend does not read
`FC_VARIABLE`: a variable pattern without instance bits has index 0, which is the
default instance. fontconfig gives no axis values, so `axisCount` is 0 for every
Linux result.

The backend owns a private configuration and never uses the process's shared one.
`open` calls `FcInitLoadConfigAndFonts`, which "Loads the default configuration
file and builds information about the available fonts" and "Returns the resulting
configuration"
(https://www.freedesktop.org/software/fontconfig/fontconfig-devel/fcinitloadconfigandfonts.html).
That configuration is passed to every call that takes an `FcConfig *`:
`FcConfigSubstitute`, `FcFontMatch` and `FcFontSort`. Each reference says that a
NULL configuration means the current one, so the backend never passes NULL
(https://www.freedesktop.org/software/fontconfig/fontconfig-devel/fcconfigsubstitute.html,
fcfontmatch.html and fcfontsort.html in the same directory). The destructor calls
`FcConfigDestroy`, which "Decrements the config reference count" and destroys the
configuration when no references are left
(https://www.freedesktop.org/software/fontconfig/fontconfig-devel/fcconfigdestroy.html).

`FcFini` is never called. Its reference says it "Frees all data structures
allocated by previous calls to fontconfig functions" and returns the library to an
uninitialized state. That would break every other user of libfontconfig in the
process (GTK, Qt, SDL, or a second nacar backend), because `RTLD_NODELETE` keeps
one shared instance. `FcConfigGetCurrent` and `FcInit` are not called either:
nothing here reads the process default.

Default substitution. `substitute` calls `FcConfigSubstitute` with the private
configuration, then fills in the defaults. If `FcConfigSetDefaultSubstitute` resolves,
the backend calls it with the private configuration. If it does not, the backend calls
`FcDefaultSubstitute`, which takes no configuration. Its reference page does not say
which configuration it uses
(https://www.freedesktop.org/software/fontconfig/fontconfig-devel/fcdefaultsubstitute.html).

`FcConfigSetDefaultSubstitute` takes a configuration as its first argument, so the
backend passes its own. Its signature is `void FcConfigSetDefaultSubstitute (FcConfig
*config, FcPattern *pattern)` in the installed `fontconfig.h` (2.18.3, lines 663-665).
It first appears in fontconfig 2.17.0 (`fontconfig/fontconfig.h.in:618`, definition
`src/fcdefault.c:289`, called from `FcDefaultSubstitute` at `src/fcdefault.c:402`). It is
absent from 2.15.0, 2.16.0, 2.16.1 and 2.16.2, searched in full.

Why the backend no longer uses `FcDefaultSubstitute` where the symbol exists: in 2.18.3,
`FcDefaultSubstitute(p)` is `FcConfigSetDefaultSubstitute(NULL, p)`
(`src/fcdefault.c:398-401`). A NULL configuration makes `FcConfigReference` create the
process-wide current configuration: it calls `FcInitLoadConfigAndFonts` and stores the
result in a static (`src/fccfg.c:342-346`). Nothing releases that configuration,
because `FcFini` is never called. Under AddressSanitizer, the earlier backend reported
112 bytes in 3 allocations, the same after one private-configuration cycle and after
three, so the allocation is made once per process. A probe without the
`FcDefaultSubstitute` call was clean. The allocation stacks run through
`FcConfigSetDefaultSubstitute` and the configuration parser, which matches the path
above; the proof is the result below, not the stacks alone. With the backend's own
configuration passed, the NULL path is gone and the ASan system test passes with no
suppression. LeakSanitizer was active in the same build: it reported this leak before
the change. Peak RSS of the debug system test (three runs each, `ru_maxrss` of the
child) was 84.3 to 85.1 MB before and 83.1 to 83.2 MB after, about 1.5 to 2 MB less.

Fontconfig 2.15.0 (Ubuntu 24.04) has no `FcConfigSetDefaultSubstitute`, so the backend
calls `FcDefaultSubstitute` there. In 2.15.0 that function has a full body
(`src/fcdefault.c:294`) and does not reference `FcConfigReference`, `FcConfigGetCurrent`
or any `FcInit*`, so it does not create the process configuration. It caches three
values in statics: the default language list (`default_langs`, `src/fcdefault.c:47`),
the default language (`default_lang`, line 97) and the program name (`default_prgname`,
line 119). `FcDefaultFini` (`src/fcdefault.c:260-290`) frees them, and `FcFini` calls
`FcDefaultFini` (`src/fcinit.c:204`); this backend never calls `FcFini`, so the caches
live until the process exits. They are statics, so LeakSanitizer should treat them as
reachable and not report them. That is inferred from the code; no 2.15.0 library was
run here. No suppression was added for them. The CI job on Ubuntu 24.04 is where this
is checked. The fallback path is exercised by a fake built without the symbol
(`NACAR_FAKE_LEGACY`), not by 2.15.0.

The fake tests check only the calls the backend makes. The counter for NULL
configurations models the internal `FcConfigReference(NULL)` path, which the fake cannot
run. The real-library evidence is the ASan result and the RSS figures above.

`findFont` requires the best match to carry the requested family name, compared
ignoring ASCII case. A family alias that fontconfig would map to another family
gives `text.no-match`. The aliases are not followed.

`fallbackFonts` keeps a sorted candidate only when its `FC_CHARSET` covers at least
one requested code point that no earlier kept candidate covers. That is the rule the
Apple backend applies. The candidate list from `FcFontSort` with `trim = 1` does not
apply it. `FcSortWalk` in fontconfig 2.18.3 (`src/fcmatch.c`, line 1115, `if (!i ||
!trim || adds_chars)`) adds the first element of the sorted set without a coverage
test, so a best match that covers none of the requested code points is returned. The
trim test compares whole charsets (`FcCharSetMerge` at `src/fcmatch.c` line 1107),
so it keeps a font that adds any code point, including one nobody asked
for. The fontconfig reference for `FcFontSort` says that with `trim` set, elements
"which don't include Unicode coverage not provided by earlier elements in the list"
are elided (https://www.freedesktop.org/software/fontconfig/fontconfig-devel/fcfontsort.html).
That sentence does not mention the first element, which is kept even when it covers
nothing.

A candidate without a file or without `FC_CHARSET` is skipped. A candidate whose
file and face index were already listed is skipped as well. When no candidate
covers a requested code point the list is empty, and `FontDiscovery` reports
`text.no-match`. `FcPatternGetCharSet` and `FcCharSetHasChar` are declared in the
installed `fontconfig/fontconfig.h` (2.18.3, lines 1031 and 612).

Reference: https://www.freedesktop.org/software/fontconfig/fontconfig-devel/
(the installed header is the signature source).

### Windows: DirectWrite, loaded at run time

`fonts-windows.cc` calls `LoadLibraryExW(L"dwrite.dll", nullptr,
LOAD_LIBRARY_SEARCH_SYSTEM32)` and `DWriteCreateFactory`. It needs
`IDWriteFactory2`, which is Windows 8.1 or later, for `GetSystemFontFallback`.

- System UI font: the family of `lfMessageFont` from
  `SystemParametersInfoW(SPI_GETNONCLIENTMETRICS)`, matched as `findFont`.
- `findFont`: `FindFamilyName`, `GetFontFamily`, `GetFirstMatchingFont`. The
  stretch is mapped to the nearest of the nine DirectWrite stretch values.
- File and face: `GetFiles` (one file is required), the file's
  `IDWriteLocalFontFileLoader` path, and `GetIndex` for the face.
- Axis values: `QueryInterface` to `IDWriteFontFace5`. A face whose
  `HasVariations` is false has no axes. Otherwise `GetFontAxisValues` reads
  every axis value, static ones included, and only the axes whose
  `IDWriteFontResource::GetFontAxisAttributes` has
  `DWRITE_FONT_AXIS_ATTRIBUTES_VARIABLE` fill `axisCount` and `axes`, in font
  order. A static axis (one the `STAT` table describes but `fvar` does not vary)
  is not a variation the face can be loaded with.
  DirectWrite stores each tag with its first character in the low byte
  (`DWRITE_MAKE_OPENTYPE_TAG`), so each tag is byte-swapped into OpenType order.
  A face with more than 16 variable axes is `text.too-many-axes`. `IDWriteFontFace5`
  needs Windows 10 version 1709, and the platform floor in
  [ADR 0004](../../decisions/0004-platform-support.md) is 1903.
- Fallback: `IDWriteFontFallback::MapCharacters` over the code points, with a
  `IDWriteTextAnalysisSource` that holds UTF-16. The locale is passed to
  `GetLocaleName`. The primary family is the base family.

Reference: https://learn.microsoft.com/windows/win32/api/dwrite/nf-dwrite-dwritecreatefactory,
https://learn.microsoft.com/windows/win32/api/dwrite_2/nn-dwrite_2-idwritefactory2,
https://learn.microsoft.com/windows/win32/api/dwrite_3/nf-dwrite_3-idwritefontface5-getfontaxisvalues and
https://learn.microsoft.com/windows/win32/api/dwrite_3/nf-dwrite_3-idwritefontresource-getfontaxisattributes

### Android: ASystemFontIterator

`fonts-android.cc` lists the system fonts once, in `open()`, with
`ASystemFontIterator_open`, `ASystemFontIterator_next` and
`ASystemFontIterator_close`. For each font it reads `AFont_getFontFilePath`,
`AFont_getCollectionIndex`, `AFont_getWeight`, `AFont_isItalic` and
`AFont_getLocale`, then calls `AFont_close`. The library links `android`
(API 29). Ranking is shared with Linux (`font-ranking.cc`).

Axis values: `AFont_getAxisCount`, `AFont_getAxisTag` and `AFont_getAxisValue`
(API 29) give the font's variation settings, as OpenType tags and float values.
The settings are sparse, so the list holds only the axes the font declares for
that `AFont`. The first 16 are copied into `axes`. When a face has more than 16,
selecting it returns `text.too-many-axes` (https://developer.android.com/ndk/reference/group/font).

The NDK gives no family name for a font: `AFont` has no name accessor (the
function list of `android/font.h`, API 29). The family is read from the face's
file instead, with `FaceDrawability::familyName` (FreeType's `family_name`, the
field the tests read too). FreeType 2.15 sets it from name ID 16 (typographic
family) when the `name` table has it and from name ID 1 otherwise
(`src/sfnt/sfobjs.c`). A CFF-only face can take its name from the CFF table
instead (`src/cff/cffobjs.c`); the tests read the same FreeType field, so the two
agree by construction. OpenType defines name ID 16 as the typographic family and
name ID 1 as its fallback (https://learn.microsoft.com/typography/opentype/spec/name).
The key is `familyKeyOfName` of that name, so `Roboto` is `roboto` and
`Noto Sans CJK JP` is `notosanscjkjp`. `fonts.xml` names its families with
generic names (`sans-serif`, `serif`, `monospace`) and a few product names
(`roboto-flex`, `source-sans-pro`), and its `<font>` entries carry PostScript
names, not family names. The file-name heuristic is removed.

`open()` reads no font file. The first `systemUiFont`, `findFont` or
`fallbackFonts` call reads every listed file once (`ensureFamilies`), and each
face is read once per (path, faceIndex). `fonts.xml` lists only some faces of a
collection: on emulator-5580, `NotoSansCJK-Regular.ttc` is listed as indexes 0 to 3,
and index 4 (`Noto Sans CJK HK`) is in the file but not in the list. Every face
of a listed file is therefore added. A face that is not listed takes its family,
its OS/2 weight and its italic flag from FreeType, and has no locale and no axis values. A file
FreeType cannot open is dropped, since nothing can draw it.

System UI font: a face whose family is `roboto`, best by locale, then italic,
then weight. If none, the best face of any family.

`fallbackFonts` follows the Apple rule. Faces are ranked by `fallbackOrder`. For
each code point, in order, a code point that a listed face maps is skipped.
Otherwise the first ranked face whose Unicode charmap maps it is listed, and the
list stops at 8. The charmap is read with `FT_Select_Charmap` (`FT_ENCODING_UNICODE`)
and `FT_Get_First_Char` and `FT_Get_Next_Char`, and kept per (path, faceIndex) by
`FaceDrawability::covers`. A face that FreeType cannot open maps nothing.

The family and collection tests run on Android with `NACAR_FONT_FACE_NAMES`, and
the coverage-listing test with `NACAR_FONT_COVERAGE_LISTING` (macOS, iOS and
Android, `tests/unit/CMakeLists.txt`).

`AFontMatcher` is not used. In a process started outside the Android framework,
`AFontMatcher_match` crashed inside libminikin (`FontCollection::getFamilyForChar`,
reached from `FontCollection::itemize`) on the first call of each of three probe
runs, with the family `sans-serif` and Latin text, on emulator-5580 (API 35,
x86_64). `ASystemFontIterator_open` works in the same process. The
collection of system fonts is filled by the framework in Zygote-forked app
processes. The iterator reads `/system/etc/fonts.xml` when that collection is
empty. `AFontMatcher_match` takes the collection from
`minikin::SystemFonts::findFontCollection` and calls `fc->itemize` without a null
check (https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/native/android/system_fonts.cpp,
`AFontMatcher_match` and `ASystemFontIterator_open`, read at `main`).

On emulator-5580 (API 35, x86_64, debug), the first `systemUiFont`, `findFont` or
`fallbackFonts` call after the open reads the family of every listed face, which
costs 35 to 51 ms, and each repeated `fallbackFonts` call costs 2.1 ms against
0.2 ms before the change. The table is in "Android backend cost, same conditions"
below.

### Apple: Core Text, macOS and iOS

`fonts-apple.cc` serves macOS and iOS, which `nacar_platform_source` selects
through the `apple` suffix. It uses the C API only, with no Objective-C. Every
owned `Create` or `Copy` result is held by a `unique_ptr` whose deleter calls
`CFRelease`. Array elements and dictionary values are `Get` results and are not
released. The file links `CoreFoundation` and `CoreText` (`src/text/fonts/CMakeLists.txt`).

A syntax check against minimal stub CoreFoundation and CoreText headers passes.
The macOS and iOS builds run on the GitHub macOS runners (ADR 0032).

- `open()` creates the system UI font once, to check that Core Text answers. It
  no longer enumerates every descriptor. Probe2 on the macOS 15.8.3 runner measured
  that enumeration at 526 descriptors in 0.112 s.
- Face index: a Core Text descriptor gives a path (`kCTFontURLAttribute`) and a
  PostScript name (`kCTFontNameAttribute`). The index comes from the file, not
  from the descriptor's position in a list:
  - a file with one face has index 0, when that face is drawable;
  - otherwise the index is the first drawable face whose PostScript names contain
    the descriptor's name. The names are name ID 6 and the named-instance names of
    `fvar`, read by `readFontFileFaces` (`font-file-faces.cc`);
  - a descriptor that matches no drawable face is dropped. The backend never guesses.
  Each file is read once and kept for the backend's lifetime. Probe1 found no
  PostScript name shared by two faces in any sampled file, so the first-match rule
  is not exercised by that sample.
- Drawable: every candidate passes `FaceDrawability` (see "Drawable faces") before
  it is returned. PingFang (`PingFangUI.ttc`, 28 faces) is hvgl-only in probe1, and
  this build's FreeType cannot draw hvgl, so its faces are dropped.
- Private families: Core Text matching returns no descriptor for a family whose
  name starts with `.`. Probe2 measured 0 descriptors for `.SF NS` and for
  `.Hiragino Sans GB Interface`, and 378 for `System Font`, whose descriptors name
  the family `.SF NS`. `findFont` on a `.`-prefixed family is `text.no-match`. The
  test for that is compiled only on macOS and iOS (`NACAR_FONT_CORE_TEXT`,
  set in `tests/unit/CMakeLists.txt`).
- `systemUiFont`: `CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)`,
  then the file of that font. The deprecated `kCTFontSystemFontType` is not used.
  A UI font with no drawable face is `text.lookup-failed`. The query's weight and
  slant are not applied: the system chooses the UI font, and the previous family
  lookup never matched its `.`-prefixed family, so the result is the same
  (probe2: UI family `.AppleSystemUIFont`).
- `findFont`: `CTFontDescriptorCreateMatchingFontDescriptors` with
  `kCTFontFamilyNameAttribute` as the mandatory attribute. Each matched descriptor
  becomes a drawable face, and it is kept only when the family name that FreeType
  reads from its file has the query's key (`familyKeyOfName`). Core Text's family
  name is not enough: on iOS the hidden `.SFUI-*` names of the system UI font are
  substituted (the log says `Client requested name ".SFUI-BoldItalic", it will get
  TimesNewRomanPSMT`), so descriptors for `System Font` can resolve to Times New
  Roman. The shared ranking picks one kept face. When none is kept and the system UI
  file (`systemUiFont`) has the query's key, that file is returned at its default
  instance; the query's weight and slant are not applied, as in `systemUiFont`. Core
  Text's documented API for the system UI font is `CTFontCreateUIFontForLanguage`
  (https://developer.apple.com/documentation/coretext/ctfontcreateuifontforlanguage(_:_:_:)).
  No match is `text.no-match`. The FreeType family read adds one `FT_New_Face` per
  face the backend first sees; that cost is not measured on Apple.
- `fallbackFonts`: for each code point, in order:
  1. `CTFontCreateForString` gives Core Text's choice. It is kept when it is
     drawable and `CTFontCopyCharacterSet` covers the code point.
  2. Otherwise, `CTFontDescriptorCreateMatchingFontDescriptors` with
     `kCTFontCharacterSetAttribute` as the mandatory attribute and a one-code-point
     `CFCharacterSet` (`CFCharacterSetCreateWithCharactersInRange`, a UTF-32 range).
     The drawable matches are sorted by path and face index. The shared ranking
     picks one: the locale against the first language of `CTFontCopySupportedLanguages`,
     then italic, then weight distance from regular. The pick is appended when it is
     not already listed.
  A code point that a listed face already covers is skipped before any Core Text
  lookup, so a face is listed only when it covers a code point that no earlier
  listed face covers. The list stops at `MAX_FALLBACK_CANDIDATES` (8). Each face's
  first supported language and coverage set are cached per (path, face index), so a
  Core Text font is created once per face.
- Measured costs (probe2, macOS 15.8.3, descriptor queries only): U+4E00 64
  descriptors in 0.053 s, U+05D0 32 in 0.006 s, U+0627 41 in 0.016 s, U+1F600 1 in
  0.033 s. The per-face font creation is cached (see above); the cached path was not
  measured.

Sources:

- SDK headers, from the mirror at https://github.com/phracker/MacOSX-SDKs,
  `MacOSX11.3.sdk/System/Library/Frameworks/CoreText.framework/Versions/A/Headers/`.
  `CTFontDescriptor.h` declares `CTFontDescriptorCreateMatchingFontDescriptors(
  CTFontDescriptorRef descriptor, CFSetRef _Nullable mandatoryAttributes)`,
  returning `CFArrayRef _Nullable`, with `CT_AVAILABLE(macos(10.5), ios(3.2),
  watchos(2.0), tvos(9.0))`. `CTFontDescriptorCreateWithAttributes(CFDictionaryRef)`
  has the same availability.
- The other Core Text calls (`CTFontCreateForString`, `CTFontCopyCharacterSet`,
  `CTFontCopySupportedLanguages`, `CTFontCreateWithFontDescriptor`,
  `CTFontCreateUIFontForLanguage`) were read from the same headers in the earlier
  session, with `CT_AVAILABLE(macos(10.5))`. `CTFontCopyAttribute` and
  `CTFontCopyPostScriptName` are unchanged from the previous revision and were not
  re-read.
- `CFCharacterSetCreateWithCharactersInRange` takes a `CFRange` in UTF-32 code
  points (`CFCharacterSet.h`, same mirror).
- Probes: `scratchpad/macprobe/out-49915305382/apple-probe-macos-15-1/` (probe1)
  and `scratchpad/macprobe/out2/apple-probe-macos-15-1/coretext2.txt` (probe2),
  from the macOS 15.8.3 runner.
- NSFontWeight values, from Chromium `ui/gfx/platform_font_mac.mm`:
  https://chromium.googlesource.com/chromium/src/+/master/ui/gfx/platform_font_mac.mm

## Drawable faces

`FaceDrawability` (`font-drawable.cc`) decides whether a face can be drawn. A
face is drawable when FreeType opens it with `FT_New_Face` at the face index, and
either:

- some glyph has an outline with points. Glyphs are loaded with
  `FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP`, in index order, and
  the scan stops at the first glyph with points; or
- the face has a fixed-size strike (`num_fixed_sizes > 0`) and some glyph loads as a
  bitmap with a non-empty size.

Opening is not enough. On the test font, a copy whose `glyf` tag was renamed to
`gxyf` opens, reports 428 glyphs, and every glyph loads, yet no glyph has an
outline point. FreeType's table directory check ignores entries past the end of
the file (`sfnt/ttload.c`, `check_table_dir`), and loading fails only for the
tables a glyph needs (`truetype/ttobjs.c`, a non-zero `glyf` without `loca`).

A face is drawable if some glyph draws, not if every glyph does.

PNG strikes are not drawable in this build. Noto Color Emoji stores its strikes
as PNG (CBDT). The Conan FreeType build does not define `FT_CONFIG_OPTION_USE_PNG`
(`freetype/config/ftoption.h`, line 276), so `FT_Load_Glyph` fails with
`Unimplemented_Feature` for every strike, and the face is reported not drawable.
Apple Color Emoji uses sbix, which is PNG too; it is drawable only through its
outlines, if any glyph has points, which is not measured here.

HVF is not drawable either. Probe1 found all PingFang faces hvgl-only. The Conan
FreeType recipe disables `hvf` for FreeType 2.15 and later (`conanfile.py`,
lines 98-100 of the Conan export), so FreeType cannot draw them.

Costs, measured on an x86-64 Linux debug build (-O0 -g), each figure a fresh
`FaceDrawability`, so each includes `FT_Init_FreeType`:

- test font `nacar-test-sans.ttf`, face 0 (428 glyphs, outlines): 0.28 to 0.36 ms over
  three runs;
- `/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc`, face 0 (CFF outlines): 3.5 to
  4.2 ms over three runs; faces 0 to 9 on a cold first run took 5 to 15 ms each;
- the synthetic bitmap-only sfnt of the test (two glyphs, one strike): 0.13 to
  0.14 ms over three runs.

The loader is more permissive. `FontFace::load` (`FT_New_Memory_Face`) accepts the
renamed-`glyf` face, so a successful load does not imply drawability. The tested
direction is the other one: a drawable face loads on the same bytes and index.

## Ranking

`font-ranking.cc` is portable and is tested on every host. A face is chosen by
its family key, then by locale (script when the wanted locale has a script
subtag, otherwise language), then italic match, then weight distance. Ties keep
the first listed face. Fallback order is: the primary family first, then the
locale match, then the rest, stable within each group. Discovery keeps the first
8 candidates.

Fallback candidates on Apple are kept only when `CTFontCopyCharacterSet` covers
the code point. On Linux a candidate is kept only when its `FC_CHARSET` covers a
requested code point that no earlier kept candidate covers. On Android the same rule
holds with FreeType's Unicode charmap (`FaceDrawability::covers`, see "Android:
ASystemFontIterator"). The Android test `a fallback query over CJK, Hebrew and Arabic
lists only faces that add coverage` checks it on emulator-5580.

## Caching

`FontDiscovery` caches results in 16 slots, replaced round-robin. The key is the
query kind, family, locale, weight, slant, stretch and, for fallback, the code
points. A cache hit copies the stored files into the caller's vector and does
not allocate once the vector has capacity. Errors are never cached.

The backend opens once. A failed `open()` is not latched, so the next query
retries it.

## Threading

`FontDiscovery` and each backend are not thread-safe. Use one instance per
thread, or serialize calls. nacar starts no threads in this module. The
fontconfig thread-safety was not confirmed from the official reference, so the
Linux backend is treated as single-threaded.

## Measurements

Each figure is the median of five rounds. A round creates a new `FontDiscovery`
and times the first query, then times 1000 cached repeats of the same query and
divides by 1000. "First" for `systemUiFont` includes opening the backend. "First"
for `fallbackFonts` is measured after a `systemUiFont` call on the same instance,
so it excludes the open. Measured with a temporary test case, since removed.

| Platform, build | systemUi first | systemUi cached | fallback first | fallback cached |
|---|---|---|---|---|
| Linux, release (g++), run 1 | 4.91 ms | 0.053 us | 14.4 ms | 0.118 us |
| Linux, release (g++), run 2 | 1.41 ms | 0.051 us | 11.3 ms | 0.120 us |
| Android, debug, emulator-5580 (API 35), run 1 | 18.8 ms | 2.28 us | 0.40 ms | 5.17 us |
| Android, debug, emulator-5580 (API 35), run 2 | 22.7 ms | 4.14 us | 0.58 ms | 3.42 us |

The two runs differ by up to 3.5 times, so the figures are a range, not a
benchmark. Android is a debug build, because no release conan folder exists for
it. Windows under Wine was not timed.

The Linux rows above were measured in an earlier session on the base code before the
coverage filter, with a query that was not recorded. They are not compared with the
figures below. The Linux fallback figures were measured again on one host, in one
session, with the same method: five rounds per run, the median of each. The query is
`zh-Hans` with the code point U+4E00, or 197 code points (CJK U+4E00 to U+4E7F, Hebrew
U+05D0 to U+05EA, Arabic U+0621 to U+064A). `systemUiFont` does not run the filter,
so its Linux figures are unchanged and not repeated. The build is release, g++ `-O2`,
with fontconfig 2.18.3 and its system configuration (1003 fonts). Each row lists the
runs of one build, and each run is the median of its five rounds.

| Linux fallback, query | build | fallback first | fallback cached | candidates |
|---|---|---|---|---|
| zh-Hans, U+4E00 | before the filter (2d1a807), runs 1 to 3 | 4.50, 4.80, 4.98 ms | 0.122, 0.125, 0.127 us | 8 |
| zh-Hans, U+4E00 | with the filter, runs 1 to 6 | 4.92 to 5.22 ms | 0.067 to 0.072 us | 1 |
| 197 code points | before the filter (2d1a807), runs 1 to 3 | 4.54, 4.94, 4.97 ms | 0.525, 0.559, 0.571 us | 8 |
| 197 code points | with the filter, runs 1 to 6 | 4.70 to 5.08 ms | 0.456 to 0.553 us | 2 |

The candidate count is after the discovery cap of 8. Before the filter the backend
returned more faces than the cap, so the list reached 8. With the filter the backend
returns only the faces that add coverage, so the cached copy moves one file instead
of eight. The first-query ranges overlap only between 4.92 and 4.98 ms, and the spread
inside each build is about 0.5 ms. This sample does not resolve a cost of the filter
below that spread. The filter adds one `FcPatternGetCharSet` and one `FcCharSetHasChar`
call per candidate. Those calls were not timed alone.

Android before and after the family and coverage change, on emulator-5580 (API
35, x86_64), debug build, same harness for both. "Before" is the backend at 2d1a807,
"after" is this change. Each figure is the median of five rounds, two runs each.
`open` is `FontBackend::open()` alone. `findFont` is `findFont("Roboto")` on a new
instance, so its first figure includes the open. The fallback probes are one code
point per query, after a `systemUiFont` call: U+4E00 with `zh-Hans`, U+05D0 with
`he-Hebr` and U+1F600 with `und-Zsye`. The fallback column "faces" is the number of
candidates each query returned.

| Build, run | open | systemUi first | systemUi cached | findFont first | findFont cached |
|---|---|---|---|---|---|
| before, run 1 | 29.3 ms | 24.6 ms | 3.25 us | 24.4 ms | 1.74 us |
| before, run 2 | 30.3 ms | 32.7 ms | 6.66 us | 31.0 ms | 1.78 us |
| after, run 1 | 36.2 ms | 76.0 ms | 1.16 us | 70.4 ms | 2.29 us |
| after, run 2 | 21.4 ms | 113.3 ms | 1.79 us | 147.9 ms | 1.87 us |

| Build, run | CJK first | CJK cached | Hebrew first | Hebrew cached | emoji first | emoji cached | faces |
|---|---|---|---|---|---|---|---|
| before, run 1 | 4.07 ms | 3.33 us | 3.77 ms | 2.68 us | 3.53 ms | 2.47 us | 8, 8, 8 |
| before, run 2 | 2.50 ms | 9.51 us | 6.62 ms | 9.48 us | 5.15 ms | 6.01 us | 8, 8, 8 |
| after, run 1 | 21.6 ms | 6.25 us | 5.57 ms | 2.62 us | 4.13 ms | 13.8 us | 1, 1, 1 |
| after, run 2 | 17.7 ms | 4.29 us | 11.7 ms | 3.09 us | 12.9 ms | 7.00 us | 1, 1, 1 |

`open` does not read a font file in either build, and it did not change within
the noise of the two runs. The first `systemUiFont` or `findFont` after the change
is slower, because `ensureFamilies` reads the family of every face of every listed
file once, about 35 to 51 ms more on this emulator (see the same-run table below).
Cached lookups stay in microseconds. The first `fallbackFonts` is slower too,
because each uncovered code point opens the faces in ranking order until one maps
it. The lists are shorter, one face for each probe here, against the first 8
ranked faces, which were not checked for coverage. The runs differ by up to 2.1
times, so these figures are a range, not a benchmark.

### Android backend cost, same conditions

Twelve process runs per build on emulator-5580 (API 35, x86_64, debug), with the
before and after binaries alternated, so both see the same device conditions. The
runs took place between 13:17:58 and 13:18:29 UTC on 2026-12-17. Each process calls
the backend directly, without `FontDiscovery`. "Before" is the backend at c69b3ac,
whose `fonts-android.cc` is the same as at 2d1a807. Each cell is the median over the
twelve runs, with the maximum in brackets. Measured with a temporary test case,
since removed.

| Metric | before | after |
|---|---|---|
| `open()` | 8.70 ms (10.20) | 8.44 ms (10.32) |
| `findFont("Roboto")`, first, includes the family read | 0.038 ms (0.041) | 39.3 ms (50.9) |
| `findFont("Roboto")`, second | 0.033 ms (0.036) | 0.035 ms (0.234) |
| `systemUiFont`, first, on a new backend | 0.038 ms (0.041) | 35.0 ms (43.3) |
| `fallbackFonts` CJK+Hebrew+Arabic, first, on a new backend | 0.27 ms (0.35) | 57.4 ms (70.3) |
| `fallbackFonts` CJK+Hebrew+Arabic, first, after `findFont` | 0.27 ms (0.36) | 21.5 ms (34.5) |
| `fallbackFonts` CJK+Hebrew+Arabic, repeated (mean of 100) | 212 us (376) | 2104 us (2303) |
| Faces in the `fallbackFonts` result | 418 | 3 |
| Faces opened with FreeType by the family read | 0 | 420 (418 listed, 2 unlisted collection faces) |
| Peak RSS growth at the first `findFont` | 0.83 MB (0.90) | 3.07 MB (3.22) |

The base `fallbackFonts` returns every ranked face (418 here), and `FontDiscovery`
keeps the first `MAX_FALLBACK_CANDIDATES` (8) of them, which is why the table above
shows 8 faces for the base. The 0.83 MB base peak is allocation noise, because the
base reads no font file. The after figures for the repeated `fallbackFonts` are
higher than the cached `FontDiscovery` figures above, because the backend repeats
the ranked walk each call and `FontDiscovery` answers from its slot cache.

### Performance: allocations per lookup

Lookups are not on a per-frame path. Repeated queries are answered from the cache,
and the cached path allocates nothing (the `text-fonts-alloc` cases). A cache miss runs
one fontconfig query. The Linux backend builds a `std::string` copy of each attribute
value in `addString`, because fontconfig needs a NUL-terminated string and a
`std::string_view` is not one. That copy is accepted for a lookup.

Measured by `text-fonts-alloc`, the Linux-only case "an uncached system UI lookup with a
locale allocates a fixed number of times" (build define `NACAR_LINUX_LOOKUP_ALLOCATION_TEST`):
one uncached `systemUiFont` call with the locale `ja-JP` makes 4 allocations on an
x86-64 Linux debug build (-O0 -g), and the test requires at most 4. The counter replaces
`operator new`, not `malloc`, so allocations inside libfontconfig are not counted. The
`addString` copy of `ja-JP` does not allocate: a 5-character string fits the
small-string buffer, so the 4 do not come from `addString`. A locale longer than 15
characters would make that copy allocate; this was not measured. The breakdown of the 4 was not traced.

## System font test gate

`tests/unit/text-fonts-system-test.cc` reads `NACAR_REQUIRE_SYSTEM_FONTS`. Each test
asks the backend for the system UI font first. When that fails and the variable is
`1`, the test fails. When the variable is unset, the test is skipped, so a broken
backend on a host without fonts passes. Each discovered Catch test carries
`SKIP_RETURN_CODE 4` (`ctest --show-only=json-v1`), the code Catch2 returns when every
case is skipped, so ctest reports a skip and not a failure.

Where CI sets it, to `1`, in every job whose host has a system font set:

- `.github/workflows/platforms.yml`: `android-emulator` (in the `ctest` script),
  `mingw-wine` (the Wine test step), `windows` (`windows-msvc` and `clang-cl`, through
  the matrix), `macos` (both runners) and `ios-simulator`.
- `.github/workflows/ci.yml`: `distributions` (the four Linux rows, which install
  fontconfig and font packages), `sanitizers` (archlinux, `ttf-dejavu` and
  `wqy-microhei`) and `coverage` (apt installs the font packages).

The variable is not set in `fuzz` (it runs only `ctest -L fuzz`), `manylinux` (no
ctest), `ios-device` (build only) or the gates job (no tests).

The fallback test checks that an installed font covers each of four scripts: Hebrew,
Arabic, CJK and emoji. With the variable set to `1`, a script that the backend maps to
no font fails the test instead of passing with a warning. The exception is the list in
`NACAR_FALLBACK_EXEMPT_SCRIPTS`, a comma-separated set of the keys `hebrew`, `arabic`,
`cjk` and `emoji`. The list is read only when the variable is `1`, an unknown key fails
the test, and each exempt script that no font covers prints a `not checked` warning, so
the log shows what was not checked. An exempt script that a font does cover still
passes. CI sets the list only in `mingw-wine`, to `emoji`, because Wine's DirectWrite
system fallback table (`system_fallback_config` in `dlls/dwrite/analyzer.c`, wine-mirror
commit `ebef8a7e271b403529f7f757c1e3e9e699165ff9`) has no emoji range. Hebrew, Arabic and
CJK come from the `fonts-noto-core` and `fonts-noto-cjk` packages that the same step
installs.

Why: with the variable unset, a backend that cannot open or find a font is reported
as skipped, so the platform passes. The `|| true` test steps of `mingw-wine` and
`android-emulator` are followed by a compare step against the expected-failure list,
so a required failure shows there as a new failure.

Forwarding to devices: `cmake/nacar-run-ios-simulator.cmake` lists the variable with
`TZ` and passes it as `SIMCTL_CHILD_NACAR_REQUIRE_SYSTEM_FONTS`.
`cmake/nacar-run-android.cmake` passes it as `NACAR_REQUIRE_SYSTEM_FONTS='1'` in the
device command. Both were checked with fake `xcrun` and `adb` on `PATH`: the value is
present when set and absent when unset. The shims are not a device.

MinGW under Wine: the DirectWrite backend works in a fresh private prefix. The Wine
build was 11.23 (wow64). `wineboot --init` created an empty prefix, and then
`nacar-test-text-fonts-system.exe` passed all 5 test cases (57 assertions) with
`NACAR_REQUIRE_SYSTEM_FONTS=1` and again without it. The variable is therefore set in
the `mingw-wine` step. The shared Wine prefix was not used.

Linux proof, fontconfig 2.18.3, the debug build, through ctest:

| Run | Variable | fontconfig configuration | Result |
| --- | --- | --- | --- |
| 1 | `1` | system (`fc-list` lists 1003 fonts) | 5 of 5 passed, exit 0 |
| 2 | `1` | `FONTCONFIG_FILE` naming a file with no font directory (`fc-list` lists 0) | 5 of 5 failed, exit 8 |
| 3 | unset | the same no-font file | 5 skipped, exit 0 |

fontconfig honours `FONTCONFIG_FILE`: the font count changes from 1003 to 0 with it set.

## Not decided

- mmap or read: the module returns paths. Whether `FontFace::load` maps the file
  or reads it is open.
- Variable fonts and weight: a request sets `wght` for a variable face whose
  backend gave no axis value, and `ital` or `slnt` for a slant request (ADR 0036,
  decision 7, after CSS Fonts 4). Apple has not run this path on hardware.
- Apple: `fonts-apple.cc` still returns no axis values. Its mapping is the second
  round of ADR 0036.
- User font directories: only the platform's own font set is searched. Directories
  the user adds (for example fontconfig `<dir>` entries or a nacar font path)
  are not read.
- Android: `AFontMatcher` only where the host guarantees an app process. That
  needs in-app detection (for example `JNI_GetCreatedJavaVMs`, public from API 31)
  and an instrumented APK test that shows the matcher works there. Until then the
  iterator's ordering approximates the system's fallback order.
- Android: a per-device cache of family names, keyed by `ro.build.fingerprint`,
  would remove the first-call family read (35 to 51 ms on the emulator, above).
  Not built. The cache file, its invalidation and its test are not written, and the
  cost on a phone is not measured.
- Linux: family aliases (fontconfig `<alias>`) are not followed.
- Apple: the Core Text backend has not run on a device, a simulator, or a Mac
  in this session. The SDK calls are cited above; the runtime behaviour is open.
  Core Text's fallback ignores the locale argument.
- Drawable: a face with only some glyphs drawable is accepted. A file that FreeType
  can draw only in part is not split.
