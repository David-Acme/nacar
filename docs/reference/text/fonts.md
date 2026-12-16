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

`FallbackQuery{primaryFamily, locale, codePoints}`: `codePoints` is 1 to 4096
Unicode scalar values, none a surrogate, none above U+10FFFF.

`FontFile{path, faceIndex}`: `path` is the font file as the platform names it.
`faceIndex` selects a face inside a collection, `.ttc` or `.otc`.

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
RTLD_NODELETE)` and resolves 18 required symbols with `dlsym`. A missing required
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
(`family`, `file`), `FcPatternGetInteger` (`index`), `FcCharSetCreate`,
`FcCharSetAddChar`, `FcCharSetDestroy`, `FcFontMatch`, `FcFontSort` with
`trim = 1`, `FcFontSetDestroy`, `FcWeightFromOpenType`.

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
- Fallback: `IDWriteFontFallback::MapCharacters` over the code points, with a
  `IDWriteTextAnalysisSource` that holds UTF-16. The locale is passed to
  `GetLocaleName`. The primary family is the base family.

Reference: https://learn.microsoft.com/windows/win32/api/dwrite/nf-dwrite-dwritecreatefactory
and https://learn.microsoft.com/windows/win32/api/dwrite_2/nn-dwrite_2-idwritefactory2

### Android: ASystemFontIterator

`fonts-android.cc` lists the system fonts once, in `open()`, with
`ASystemFontIterator_open`, `ASystemFontIterator_next` and
`ASystemFontIterator_close`. For each font it reads `AFont_getFontFilePath`,
`AFont_getCollectionIndex`, `AFont_getWeight`, `AFont_isItalic` and
`AFont_getLocale`, then calls `AFont_close`. The library links `android`
(API 29). Ranking is shared with Linux (`font-ranking.cc`).

The NDK gives no family name for a font. The family is therefore the file name
before the first `-`, `.` or `_`, lowercased, with spaces removed. Roboto is
`Roboto-Regular.ttf` and so `roboto`. This is a heuristic and is documented as
such. Faces inside a collection cannot be selected by family name, so the
collection test is compiled out on Android (`NACAR_FONT_FACE_NAMES`).

System UI font: a face whose family is `roboto`, best by locale, then italic,
then weight. If none, the best face of any family.

`AFontMatcher` is not used. In a process started outside the Android framework,
`AFontMatcher_match` crashed inside libminikin (`FontCollection::getFamilyForChar`
with a null collection) for every family and text tried, on emulator-5580
(API 35, x86_64). `ASystemFontIterator_open` works in the same process. The
collection of system fonts is filled by the framework in Zygote-forked app
processes. The iterator reads `/system/etc/fonts.xml` when that collection is
empty. See https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/native/android/system_fonts.cpp.

### Apple: Core Text, macOS and iOS

`fonts-apple.cc` serves macOS and iOS, which `nacar_platform_source` selects
through the `apple` suffix. It uses the C API only, with no Objective-C. Every
owned `Create` or `Copy` result is held by a `unique_ptr` whose deleter calls
`CFRelease`. Array elements and dictionary values are `Get` results and are not
released. The file links `CoreFoundation` and `CoreText` (`src/text/fonts/CMakeLists.txt`).

Nothing in this file has been compiled against the SDK on this host. A syntax
check against minimal stub CoreFoundation and CoreText headers passes. The
macOS and iOS builds run on the GitHub macOS runners (ADR 0032).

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
  test for that is compiled only on macOS and iOS (`NACAR_FONT_PRIVATE_FAMILIES_HIDDEN`,
  set in `tests/unit/CMakeLists.txt`).
- `systemUiFont`: `CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)`,
  then the file of that font. The deprecated `kCTFontSystemFontType` is not used.
  A UI font with no drawable face is `text.lookup-failed`. The query's weight and
  slant are not applied: the system chooses the UI font, and the previous family
  lookup never matched its `.`-prefixed family, so the result is the same
  (probe2: UI family `.AppleSystemUIFont`).
- `findFont`: `CTFontDescriptorCreateMatchingFontDescriptors` with
  `kCTFontFamilyNameAttribute` as the mandatory attribute. Each matched descriptor
  becomes a drawable face. Its family key is the query's key, because Core Text
  matched it: `System Font` matches `.SF NS` descriptors. The shared ranking picks
  one face. No drawable match is `text.no-match`.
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
  The list stops at `MAX_FALLBACK_CANDIDATES` (8). Once it is full, later code
  points are not searched. Before this change every code point was searched and the
  list was cut afterwards; the early stop is a judgment call.
- Measured costs (probe2, macOS 15.8.3, descriptor queries only): U+4E00 64
  descriptors in 0.053 s, U+05D0 32 in 0.006 s, U+0627 41 in 0.016 s, U+1F600 1 in
  0.033 s. The per-candidate `CTFontCreateWithFontDescriptor` and language query
  were not measured.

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

Costs on the debug build of this host (`-O0 -g`), each figure a fresh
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
the code point. On Android nothing checks coverage: the ordering is the only
signal. The Android real-backend test checks that a returned candidate covers each
probe code point and skips only when none does.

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

### Performance: allocations per lookup

Lookups are not on a per-frame path. Repeated queries are answered from the cache,
and the cached path allocates nothing (the `text-fonts-alloc` cases). A cache miss runs
one fontconfig query. The Linux backend builds a `std::string` copy of each attribute
value in `addString`, because fontconfig needs a NUL-terminated string and a
`std::string_view` is not one. That copy is accepted for a lookup.

Measured by `text-fonts-alloc`, the Linux-only case "an uncached system UI lookup with a
locale allocates a fixed number of times" (build define `NACAR_LINUX_LOOKUP_ALLOCATION_TEST`):
one uncached `systemUiFont` call with the locale `ja-JP` makes 4 allocations on the
debug build on this host, and the test requires at most 4. The counter replaces
`operator new`, not `malloc`, so allocations inside libfontconfig are not counted. The
`addString` copy of `ja-JP` does not allocate: a 5-character string fits the
small-string buffer, so the 4 do not come from `addString`. A locale longer than 15
characters would make that copy allocate; this was not measured. The breakdown of the 4 was not traced.

## Test results, font-apple branch

Commits `c075969`, `f3336a4` and `c38f65d`, on this host, gcc debug preset
(`build/debug`), `CCACHE_DISABLE=1`, `-j 2`:

- Full build, `cmake --build build/debug`: 0 warnings, exit 0.
- ctest: 2826 of 2827 passed. The one skip is `rust-bindings-drift`, which this
  branch does not touch.
- `nacar-test-text-fonts-file-faces` (portable): 58 assertions in 10 test cases.
  It includes a generated bitmap-only sfnt, because Noto Color Emoji is PNG and
  this build cannot draw PNG strikes.
- `nacar-test-text-fonts-system` on Linux: 59 assertions in 5 test cases.
- clang-tidy, `-p build/debug`, on the changed Linux files (`font-file-faces.cc`,
  `font-drawable.cc`, `text-fonts-file-faces-test.cc`, `text-fonts-system-test.cc`):
  exit 0.
- clang-format `--dry-run --Werror` over `src/text/fonts` and both test files: clean.
- Six gates (`comments`, `banned`, `layout`, `log-content`, `abi`, `deps`): exit 0.
- Apple: `fonts-apple.cc` passes a syntax-only check against minimal CoreFoundation
  and CoreText stub headers, with the project's warning flags. It is not compiled
  against the SDK, and no Core Text call was run.

Not run in this session: the clang-debug, asan and release presets, MinGW under
Wine, the Android emulator, and any macOS or iOS build or test. The macOS and iOS
jobs on the GitHub runners are the first place the Apple code is compiled.

## Test results

Each build below was built in full with zero warnings, then its full ctest was
run. The tree was commit `5a0c5d1`, which contains the module's changes and the
fix for the clang-tidy findings of `6306478`.

| Build | Warnings | ctest |
| --- | --- | --- |
| gcc debug (`build/debug`) | 0 warnings | 2383 of 2383 passed |
| clang debug (`build/clang-debug`) | 0 warnings | 2383 of 2383 passed; tidy 0 findings |
| asan, ASan and UBSan (`build/asan`) | 0 warnings | 2383 of 2383 passed, no LeakSanitizer suppression |
| release (`build/release-fd`) | 0 warnings | 2383 of 2383 passed |
| MinGW x86_64 under Wine (`build/mingw-fd`) | 0 warnings | 2173 of 2173 passed; 14 skipped, none font-related |
| Android x86_64 on emulator-5580 (`build/android-fd`) | 0 warnings | 2101 of 2101 passed; 1 skipped, a CLI FIFO test |

The same tree also passes the eight `nacar-gate` gates (`comments`, `banned`,
`layout`, `log-content`, `licenses`, `abi`, `deps`, `includes`), the format check
(466 files clean) and the Apple syntax check for macOS and iOS (no output). The
Windows tests run under Wine, not on Windows. The Android tests ran on the
emulator; the Catch2 output of the real-backend tests showed no skip or warning:
the system UI font (4 assertions), fallback for Hebrew, Arabic, CJK and emoji
(8), `findFont` with no match (2), `findFont` returns the named family (5), the
system UI file loads (2), and a repeated system UI query allocates nothing (2).

Not run here: Apple (only the syntax check against the SDK headers, see
above), the CI jobs in `.github/workflows/ci.yml`, and a run on a physical
Windows, macOS or iOS device.

Commit `3fdf96d` changed six helpers to take parameter structs (RULES.md,
"Parameters and dependencies"). After that change the full matrix above was not
repeated; the text-fonts binaries were re-run instead: the fontconfig, system, alloc,
ranking and discovery tests on clang-debug, ASan (no LeakSanitizer suppression) and
release, all passing; the full clang-debug build with 0 warnings; the full tidy target
with 0 findings; format (466 files clean); the 8 gates, all exit 0. MinGW under Wine
(a private prefix) ran 45 of 45 selected tests, and Android on emulator-5580 ran 44 of
44. The selection is every test in the text-fonts binaries built for that platform, by
name, so a name shared by two binaries counts twice.

Round D re-run, on this commit's tree. Each build of the debug and clang-debug
presets was cleaned and rebuilt in full. Each text-fonts binary was run on its own,
with `LSAN_OPTIONS` unset.

| Build | Warnings | Result |
| --- | --- | --- |
| gcc debug (`build/debug`) | 0 | five binaries pass: text-fonts 109 assertions, ranking 31, system 59, fontconfig 96, alloc 9 |
| clang debug (`build/clang-debug`) | 0 | the same five pass; tidy target 0 errors |
| asan (`build/asan`) | 0 | the same five pass |
| release (`build/release-fd`) | 0 | the same five pass |
| MinGW x86_64 under Wine (`build/mingw-fd`), private prefix | 0 | 45 of 45 pass, 0 skipped, with `NACAR_REQUIRE_SYSTEM_FONTS=1` |
| Android x86_64 on emulator-5580 (`build/android-fd`) | 0 | 44 of 44 pass, 0 skipped, with `NACAR_REQUIRE_SYSTEM_FONTS=1` forwarded by the launcher |

Format: 466 files clean. The eight gates exit 0. The Apple syntax check and the
Apple tidy run for macOS and iOS exit 0 with no output.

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
- Variable font instances: the module returns the file and face index. Named
  instances and axis values are not selected.
- User font directories: only the platform's own font set is searched. Directories
  the user adds (for example fontconfig `<dir>` entries or a nacar font path)
  are not read.
- Android: `AFontMatcher` inside an app process, once nacar has in-app detection
  (for example `JNI_GetCreatedJavaVMs`, public from API 31) and an instrumented
  APK test. Until then the iterator's ordering approximates the system's fallback
  order.
- Linux: family aliases (fontconfig `<alias>`) are not followed.
- Apple: a descriptor for a named instance maps to the face that carries it.
  `FontFile` has no instance field, so FreeType draws the default instance. Selecting
  an instance needs a field that is not added here.
- Apple: the Core Text backend has not run on a device, a simulator, or a Mac
  in this session. The SDK calls are cited above; the runtime behaviour is open.
  Core Text's fallback ignores the locale argument.
- Drawable: a face with only some glyphs drawable is accepted. A file that FreeType
  can draw only in part is not split.
