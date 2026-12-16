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

- Enumeration, once in `open()`: `CTFontCollectionCreateFromAvailableFonts` and
  `CTFontCollectionCreateMatchingFontDescriptors`. From each descriptor the path
  comes from `kCTFontURLAttribute`, the PostScript name from `kCTFontNameAttribute`,
  the family from `kCTFontFamilyNameAttribute`, the first entry of
  `kCTFontLanguagesAttribute`, and the weight and italic bit from
  `kCTFontTraitsAttribute`. `CTFontManagerCopyAvailableFontURLs` is not used: its
  header marks it unavailable on iOS.
- Face index: `CTFontManagerCreateFontDescriptorsFromURL` lists the faces of one
  file. A face's index is its position in that list, found by PostScript name, and
  each file is read once. The assumption that the list is in face order is not
  checked on a device.
- Weight: `kCTFontWeightTrait` is in [-1, 1]. It maps to the nearest of the nine
  AppKit `NSFontWeight` values (ultraLight -0.8 is 100, black 0.62 is 900). Italic
  is the `kCTFontTraitItalic` bit of `kCTFontSymbolicTrait`.
- `systemUiFont`: `CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)`.
  The deprecated `kCTFontSystemFontType` is not used. The family of that font
  picks a listed face by weight and slant, through the shared ranking. If no listed
  face has the family, the file of the UI font itself is returned.
- `findFont`: the shared ranking, as on Linux and Android. An empty family is
  `text.no-match`.
- `fallbackFonts`: `CTFontCreateWithName` with the primary family (the UI font when
  it is empty) is the base. For each code point, `CTFontCreateForString` gives the
  font Core Text chooses. A font is kept only when `CTFontCopyCharacterSet` covers
  the code point, and each file is listed once, in order. The locale is not passed
  to Core Text. Its fallback follows the user's language list, so the locale does
  not change the result on this platform.

Sources:

- SDK headers, from the macOS 10.13 and 11.3 SDKs mirrored at
  https://github.com/phracker/MacOSX-SDKs: `CoreText.framework/Versions/A/Headers/`
  `CTFont.h`, `CTFontCollection.h`, `CTFontDescriptor.h`, `CTFontManager.h`,
  `CTFontTraits.h`, and `CoreFoundation.framework/Versions/A/Headers/` `CFString.h`,
  `CFURL.h`. The signatures and the availability macros were read from these. The
  11.3 SDK marks none of the functions used here as deprecated.
- Core Text Functions index: https://developer.apple.com/documentation/coretext/core-text-functions.
  The pages of the individual functions were not fetched.
- NSFontWeight values, from Chromium `ui/gfx/platform_font_mac.mm`:
  https://chromium.googlesource.com/chromium/src/+/master/ui/gfx/platform_font_mac.mm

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
- Apple: the face index assumes that `CTFontManagerCreateFontDescriptorsFromURL`
  lists a file's faces in face order; the Core Text backend has not run on a
  device or simulator yet. Core Text's fallback ignores the locale argument.
