# 0036. Variable system fonts: the face, the named instance and the axis values

Status: Accepted, 2026-12-17 (auditor review of the Linux, Android, Windows and Apple backends). Builds on [ADR 0010](0010-paragraph-layout.md) (HarfBuzz and FreeType are the shaping and outline engines), applies [ADR 0004](0004-platform-support.md) (platform floors) and follows [ADR 0031](0031-recommended-solution-not-the-quick-route.md).

## Context

A system font lookup returns a `FontFile` (path and face index). On Linux, fontconfig lists every named instance of a variable font as its own pattern, and the instance number is packed into the upper bits of `FC_INDEX`. The backend copied `FC_INDEX` unchanged into `FontFile::faceIndex`, and `FontFace::load` then compared the whole value with the face count. Every variable font failed on Linux with `font.face-index-out-of-range`. The defect was reproduced on the implementer's machine: `fc-match 'Rubik:bold'` gives `327680 /usr/share/fonts/TTF/Rubik%5Bwght%5D.ttf`, and `findFont` plus `FontFace::load` failed on that file before the change.

The other backends had the same gap in a different form. Android (`AFont`) and Windows (DirectWrite) describe a system font by its axis values, not by an instance number. Both backends ignored those values, so the weight that the system gives through an axis was lost.

## Research

The convention for the packed index is shared by both engines and is confirmed by the local library sources.

- FreeType: `face_index` bits 0 to 15 are the face, and bits 16 to 30 are the named instance, starting with 1 (0 means no named instance). `FT_Set_Named_Instance` takes the same 1-based number. FreeType headers in `freetype/freetype.h` and `freetype/ftmm.h` of Conan's FreeType 2.15.0.
- HarfBuzz 15.0.0: `hb_face_create` keeps `index & 0xFFFF`. `hb_font_create` applies `(index >> 16) - 1` through `hb_font_set_var_named_instance`, which takes a 0-based index (`src/hb-font.cc`, around line 2150, and `src/hb-face.cc`, line 170). `hb_font_set_variations` starts from the named instance's coordinates and overrides only the axes it lists (`src/hb-font.cc`, `hb_font_set_variations`).
- fontconfig, measured on the implementer's machine with `fc-query` on `Rubik[wght].ttf`: the default instance is `index 0` with `variable: True`, and the named instances are `Regular` 131072, `Bold` 327680 and `Black` 458752. So `FC_INDEX` is `((instance + 1) << 16) | face`, the same 1-based number.
- Skia, the reference for other platforms:
  - Linux: `SkFontMgr_fontconfig.cpp` passes `FC_INDEX` unchanged to `SkFontArguments().setCollectionIndex`. `SkFontHost_FreeType.cpp` opens the face with `(instanceIndex << 16) + faceIndex`. Skia never reads `FC_VARIABLE`. https://github.com/google/skia/blob/main/src/ports/SkFontMgr_fontconfig.cpp and https://github.com/google/skia/blob/main/src/ports/SkFontHost_FreeType.cpp
  - Android: `SkFontMgr_android.cpp` does not call `AFont_*`. It parses the framework's font XML and uses its own scanner, so it has no precedent for the NDK axis calls.
  - Windows: `SkFontMgr_win_dw.cpp` converts each OpenType tag with `SkEndianSwap32`, because DirectWrite stores tags little-endian.
  - CoreText: `SkTypeface_mac_ct.cpp` keys the variation dictionary by the axis identifier (the tag as an integer), stores double values clamped to the axis range, and applies them with `CTFontCreateCopyWithAttributes`. https://github.com/google/skia/blob/main/src/ports/SkTypeface_mac_ct.cpp
- Chromium, Blink's Linux font cache (`third_party/blink/renderer/platform/fonts/linux/font_cache_linux.cc`): it passes the fallback's TrueType collection index through unchanged and reads no named-instance bits, so it does not decode the fontconfig packing either. The file that supplies that index was not checked. Read 2026-12-16. https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/platform/fonts/linux/font_cache_linux.cc
- OpenType `fvar`, "Variation Instance Selection": an axis value below `minValue` is `minValue`, and one above `maxValue` is `maxValue`. Tags are four characters stored big-endian (`wght` is `0x77676874`). https://learn.microsoft.com/typography/opentype/spec/fvar
- Android NDK (API 29): `AFont_getAxisCount`, `AFont_getAxisTag` and `AFont_getAxisValue` give the font variation settings of one `AFont`, as OpenType tags and float values. The NDK example is a bold italic font with `wght` 700 and `slnt` -12, so the list is sparse. https://developer.android.com/ndk/reference/group/font
- DirectWrite: `IDWriteFontFace5::GetFontAxisValues` returns every axis value of the face, in font order, clamped to the supported range. It requires Windows 10 build 16299 (1709). `DWRITE_FONT_AXIS_VALUE` has `axisTag` and `value`. https://learn.microsoft.com/windows/win32/api/dwrite_3/nf-dwrite_3-idwritefontface5-getfontaxisvalues and https://learn.microsoft.com/windows/win32/api/dwrite_3/ns-dwrite_3-dwrite_font_axis_value. `DWRITE_MAKE_OPENTYPE_TAG` packs the first character into the low byte (`dwrite.h` in the llvm-mingw headers), which is the reverse of OpenType order.
- Windows minimum: [ADR 0004](0004-platform-support.md) sets Windows 10 version 1903, so `IDWriteFontFace5` is always present. Skia's fallback, which drops axis values when the interface is missing, is therefore never reached.
- Axis counts: on the implementer's machine, 866 installed font files were read with fontTools. Eight are variable faces, the largest has 6 axes (`GoogleSansFlex`), and the largest instance count is 18. Published sources disagree on the axis count of Roboto Flex (12 in one, 13 tags in another), so this record does not rely on that number. The bound of 16 is set from the local measurement with headroom.

## Decision

1. `FontFile` carries the face and the variation:
   - `faceIndex` is the collection index, bits 0 to 15. The upper bits are never stored in it.
   - `namedInstance` is the instance number as FreeType and HarfBuzz count it: 0 is the default instance, and `n` is the instance at position `n` of the `fvar` instance list, counted from 1. A default-constructed `FontFile` therefore selects the default instance. (A 0-based number would make the default `FontFile{}` select the first instance.)
   - `axisCount` and `axes`, a bounded inline array of `FontAxisValue{tag, value}`. `tag` is the OpenType tag in big-endian order, and `value` is a float.
2. The bound is `MAX_FONT_AXES = 16`. The array takes 128 bytes, and the bound covers the largest variable font measured locally (6 axes) and the 12 to 13 axes of Roboto Flex, with headroom. Android settings are sparse and need far fewer. A backend that receives more than 16 values returns `text.too-many-axes` (DirectWrite, Android). It never truncates the list, because a truncated list would render a different instance.
3. `FontFace::load(bytes, const FontFile&)` validates in this order:
   - the face index: it must be at most `0xFFFF` and below `hb_face_count`. Otherwise `font.face-index-out-of-range`;
   - the axis count: at most 16, otherwise `font.too-many-axes`;
   - the named instance: at most `hb_ot_var_get_named_instance_count`, otherwise `font.named-instance-out-of-range`;
   - each axis value: it must be finite, or `font.invalid-axis-value`. The tag must appear in the font's `fvar`, or `font.unknown-axis`. Each tag may appear once, or `font.duplicate-axis`.
   - A value outside the axis range is clamped to `[minValue, maxValue]`, as the `fvar` specification says and as DirectWrite does. It is not an error.
4. Application. The named instance is set first, with `FT_Set_Named_Instance` (FreeType) and `hb_font_set_var_named_instance` (HarfBuzz, index minus 1). The axis values follow:
   - FreeType: `FT_Get_MM_Var` gives the axis tags and exact 16.16 limits. The clamped value, rounded to 1/65536, goes into the full coordinate array (`FT_Get_Var_Design_Coordinates` first, so the other axes keep the instance's values), applied with `FT_Set_Var_Design_Coordinates`.
   - HarfBuzz: `hb_font_set_variations` receives the same rounded value as a float. Both engines therefore see one coordinate, and the result for an axis that is not listed is the instance's value in both.
5. Backends:
   - Linux: `FC_INDEX` splits into `faceIndex = index & 0xFFFF` and `namedInstance = index >> 16`. Fontconfig gives no axis values.
   - `FC_VARIABLE` is not read. A variable pattern without instance bits has `FC_INDEX` 0, which is the default instance, so `namedInstance` is 0 without a separate check. The fontconfig test for weight 400 (`namedInstance` 0) covers this case. Reading `FC_VARIABLE` would add no information to the lookup.
   - Android: `AFont_getAxisCount`, `AFont_getAxisTag` and `AFont_getAxisValue` fill the axes of each face. A face with more than 16 settings is an error when it is selected.
   - Windows: `IDWriteFontFace5::GetFontAxisValues` fills the axes. Each tag is byte-swapped from DirectWrite's little-endian packing to OpenType order. A platform that reports no axis values leaves them empty (decision 8).
   - Apple: not changed here. The planned mapping follows Skia's `SkTypeface_mac_ct.cpp`: the axis identifier is the tag as an integer, the value is a double clamped to the axis range, and the copy is made with `CTFontCreateCopyWithAttributes`. This is the second round, after the rewrite of `fonts-apple.cc` is merged.
6. Allocation. `FontFace::load` allocates nothing beyond its handles, except two temporary buffers. `FT_Get_MM_Var` allocates inside FreeType and is freed before `load` returns. The coordinate array is a `std::vector` sized by the face's axis count, and it exists only when axis values are given. FreeType needs an array of the full axis count, and no fixed bound on that count is in the spec.
7. Requests. A lookup records what it asked for: `FontFile.requestedWeight` (0 when there is no request) and `requestedSlant`. Font discovery stamps both on every result, and the cache keeps the backend's files unstamped. `FontFace::load` then sets the variable axes that the backend did not set, as CSS Fonts 4 maps the query to variations:
   - Weight: `wght` takes the requested weight. CSS Fonts 4 section 2.2.2, "Missing weights": "For TrueType / OpenType fonts that use variations, the wght variation is used to implement varying weights." The value is clamped to the `fvar` range of decision 4. Section 4.4 of the same specification says that variation values are clamped to the values the font file supports. The specification text fetched for this record does not state the clamp for weight in one sentence, so the clamp rests on section 4.4 together with the `fvar` rule.
   - Italic: `ital` is set to 1 when the face has an `ital` axis. CSS Fonts 4 section 5.2, "Matching font styles": "For variable fonts with an ital axis, a match is created by setting the ital value to 1." When the face has no `ital` axis but has `slnt`, `slnt` takes -14, as the next item describes.
   - Oblique: `slnt` takes -14. Section 2.4 says "The lack of an <angle> represents 14deg", and section 5.2 says "For variable fonts with a slnt axis, a match is created by setting the slnt value with the specified oblique value." CSS angles are clockwise-positive and `slnt` is counter-clockwise-positive, so 14deg is -14. Section 5.2 also says "The ital axis is not used to satisfy an oblique request."
   - A value the backend set is never overridden. An axis listed in `axes` keeps its value, and a named instance (`namedInstance` nonzero) sets every axis, so it suppresses all request defaults.
   - A static font, with no variations, ignores the request.
8. Platforms without axis values. Wine's `IDWriteFontFace5::GetFontAxisValues` returns `E_NOTIMPL`: in Wine master, `dwritefontface5_GetFontAxisValues` is a stub (`dlls/dwrite/font.c:1941-1947`, a `FIXME` followed by `return E_NOTIMPL`). The auditor checked that source on 2026-12-17. The implementer could not fetch it, because GitLab blocks automated access and no Wine tree is installed locally. The observed HRESULT is `-2147467263` (`0x80004001`) with Wine 11.23 on a variable face created by the in-memory loader.
   - Exactly `E_NOTIMPL` from `GetFontAxisValues` means "the platform reports no axis values". The file then has `axisCount` 0, which selects the default instance, and decision 7 still applies to the face.
   - Every other failed HRESULT stays an error (`text.lookup-failed`, with the HRESULT in the detail). A `DirectWrite` fault is never converted into the fallback.
   - The rule is `platformReportsNoAxisValues`, a pure function in `font-axis-values.cc`. The tag conversion and the count check are pure too, and their tests run on every platform. The Windows test asserts the real axis values on native Windows. Under Wine it detects Wine in the test code only (`wine_get_version` in `ntdll.dll`) and asserts the fallback. Production code does not branch on Wine.

## Consequences

- A system variable font loads at its instance on Linux. On this machine, the `fc-match 'Rubik:bold'` index `327680` decodes to face 0 and named instance 5, and that decoding is what the fontconfig tests assert with the fake variable font.
- Every backend's result is a complete description. A font file alone is no longer enough to render a lookup result, so the callers of `FontFace::load` pass the `FontFile`.
- `text` now depends on `text-fonts`, so the layer graph has one new edge, pointing downward. `text-fonts` does not depend on `text`.
- Errors are explicit. A font the backend cannot describe fails the lookup and does not fall back to the default instance.
- A variable font without a matching named instance now renders at the requested weight, because decision 7 sets `wght`. Before this record it kept its default weight.
- Requests reach every backend's result, Apple's included, because discovery stamps them. Apple's values come from the shared `FontFace::load`, and no Apple machine has run this path, so Apple is untested for decision 7.
- Backends that report explicit axis values (Android, DirectWrite) decide the weight for those faces. Decision 7 sets only the axes they leave out.
- Under Wine, a variable system font resolves to its default instance, with the request of decision 7 applied. Native Windows keeps the DirectWrite values.
- Fuzzing: `tests/fuzz/text-font-load-fuzz.cc` now selects a named instance and up to 17 axis entries (declared tags, an unknown tag, a duplicate, and non-finite values). A 60-second run under ASan and UBSan executed 132097 inputs with no finding, and the eight committed seeds replay clean.

## Open

- Apple. The mapping in decision 5 is not implemented in this record.
- HarfBuzz stores coordinates as float. A value whose 16.16 form needs more than 24 significant bits (for example 1000.1) is rounded by the float conversion, while FreeType keeps the 16.16 value. The two engines can then differ for such a value. The equality tests use integer axis values, which are exact in both.

## Alternatives

- **Pass the packed index through as FreeType does.** FreeType's `face_index` packs the instance in bits 16 to 30, so it cannot represent instances above 32767. Explicit `FT_Set_Named_Instance` and `hb_font_set_var_named_instance` have no such limit, and they also apply the axis values in the same step.
- **Unbounded axis storage.** A `std::vector` in `FontFile` would allocate on every lookup, and a `std::array` bound avoids that. The bound and its error are documented above.
- **Clamping or rejecting out-of-range values.** Rejecting would refuse values that the platforms accept: DirectWrite clamps, and the `fvar` specification says to clamp. Clamping is what both do.

## Sources

- Chromium, `font_cache_linux.cc`, read 2026-12-16: https://chromium.googlesource.com/chromium/src/+/refs/heads/main/third_party/blink/renderer/platform/fonts/linux/font_cache_linux.cc
- Skia, `SkFontMgr_fontconfig.cpp`, `SkFontHost_FreeType.cpp`, `SkFontMgr_win_dw.cpp`, `SkTypeface_mac_ct.cpp`, retrieved 2026-12-16: https://github.com/google/skia
- OpenType 1.9.1, `fvar` table: https://learn.microsoft.com/typography/opentype/spec/fvar
- Android NDK, font group: https://developer.android.com/ndk/reference/group/font
- Microsoft Learn, `IDWriteFontFace5::GetFontAxisValues` and `DWRITE_FONT_AXIS_VALUE`: https://learn.microsoft.com/windows/win32/api/dwrite_3/nf-dwrite_3-idwritefontface5-getfontaxisvalues
- Wine master, `dlls/dwrite/font.c:1941-1947` (`dwritefontface5_GetFontAxisValues` returns `E_NOTIMPL`), checked by the auditor on 2026-12-17. The source is at https://gitlab.winehq.org/wine/wine (GitLab blocked the implementer's automated fetch).
- FreeType 2.15.0 `freetype/freetype.h` (`FT_FaceRec::face_index`) and `freetype/ftmm.h` (`FT_Set_Named_Instance`), Conan package `freet2f4ea76c3ab29`.
- HarfBuzz 15.0.0 `src/hb-font.cc` (`hb_font_create`, `hb_font_set_variations`) and `src/hb-face.cc`, Conan package `harfb2b6fba8debfc9`.
- fontconfig, `fc-query` and `fc-match` on `/usr/share/fonts/TTF/Rubik%5Bwght%5D.ttf` on the implementer's machine.
- CSS Fonts Level 4, sections 2.2.2, 2.4, 4.4 and 5.2, read 2026-12-17: https://www.w3.org/TR/css-fonts-4/
