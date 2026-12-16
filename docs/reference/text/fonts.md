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
`fonts.backend-unavailable` (the backend could not open), `fonts.no-match`
(nothing fits; an empty result is never a success), `fonts.invalid-query`
(validation failed before any lookup) and `fonts.lookup-failed` (the platform
call failed). On error the caller's `out` is left unchanged.

The codes are `fonts.*`, not `text.fonts.*` as the brief had it. `RULES.md`
asks for the `<module>.<kebab>` form, and the module name is `fonts`.

## Backends

`openPlatformBackend()` picks one backend per platform. Each one is an
implementation of `FontBackend` in its own `fonts-<platform>.cc`.

### Linux: fontconfig, loaded at run time

`fonts-linux.cc` calls `dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL |
RTLD_NODELETE)` and resolves 17 symbols with `dlsym`. A missing symbol is
`fonts.backend-unavailable` and the error names the symbol. fontconfig is not
linked, shipped or vendored, so it has no licence record (see
`gates/licenses.md`, "System libraries").

Calls, as declared in the installed `fontconfig/fontconfig.h` (2.18.3):
`FcConfigGetCurrent`, `FcConfigSubstitute` with `FcMatchPattern`,
`FcDefaultSubstitute`, `FcPatternCreate`, `FcPatternDestroy`,
`FcPatternAddString` (`family`, `lang`), `FcPatternAddInteger` (`weight`,
`slant`, `width`), `FcPatternAddCharSet` (`charset`), `FcPatternGetString`
(`family`, `file`), `FcPatternGetInteger` (`index`), `FcCharSetCreate`,
`FcCharSetAddChar`, `FcCharSetDestroy`, `FcFontMatch`, `FcFontSort` with
`trim = 1`, `FcFontSetDestroy`, `FcWeightFromOpenType`.

The backend uses the library's current configuration. It does not destroy it.
`findFont` requires the best match to carry the requested family name, compared
ignoring ASCII case. A family alias that fontconfig would map to another family
gives `fonts.no-match`. The aliases are not followed.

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

### Apple: not implemented

`fonts-apple.cc` is a stub. Every call returns `fonts.backend-unavailable` with
the detail "the Core Text backend is not implemented yet". The stub keeps the
macOS and iOS configure working, because `nacar_platform_source` requires one
file per platform. It was only syntax-checked on Linux; no Apple SDK is here.

## Ranking

`font-ranking.cc` is portable and is tested on every host. A face is chosen by
its family key, then by locale (script when the wanted locale has a script
subtag, otherwise language), then italic match, then weight distance. Ties keep
the first listed face. Fallback order is: the primary family first, then the
locale match, then the rest, stable within each group. Discovery keeps the first
8 candidates.

Fallback candidates are not checked for code point coverage on Android: the
ordering is the only signal. The Android real-backend test checks that a returned
candidate covers each probe code point and skips only when none does.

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

## Test results

Pending: per-platform runs.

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
- Apple: the Core Text backend, and how a face index is obtained there.
