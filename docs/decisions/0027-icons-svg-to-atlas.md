# 0027. Icons: SVG to paths at build time, rasterized into the glyph atlas at device pixels

Status: Proposed, 2026-12-15. Draft from proposal §9.3, §11.1, §12, §17.4, §19.1, §23 and §28. The owner accepts or changes it. Numbering: proposal Appendix C calls this topic 0019; this repository numbers it 0027 in writing order.

## Context

Proposal §12 chooses how icons reach the screen. It compares four options:

- An icon font. This is what the proposal's Argus app does today. Tree-shaking works, but icons that are not constants break it, and cutting a variable font broke Material Symbols.
- SVG to paths in the build, then a device-pixel atlas. This is the choice. It draws a quad per icon, as glyphs do. It rasterizes exactly at the device size.
- MSDF (msdfgen). The proposal rejects it for 16 to 24 px icons, because strokes under about 2 px lose detail in the distance field and MSDF has no hinting. It is for icons that scale with zoom, in version 1.x.
- SVG at run time (ThorVG or lunasvg). The proposal rejects it, because the parser and the library go into the binary. It stays inside the build tool only.

Two other facts shape the decision. §11.1 puts icons in the `mask` kind, which is the same kind as glyphs (ADR [0025](0025-render-primitives.md)). §28, decision 6, approves Phosphor as the default icon set.

Licences. §23 allows lunasvg or ThorVG in the build, both MIT. The lunasvg repository on GitHub states the MIT licence. ThorVG's MIT licence was found in a secondary source (Wikipedia). Phosphor is MIT (its homepage repository on GitHub). The proposal gives Lucide as ISC, Tabler as MIT and Material Symbols as Apache-2.0. Those three were not checked here.

The repository has no icon code. Spike S1 used a procedural glyph atlas, not icons (S1 Not measured). No icon measurement exists.

## Decision

1. Conversion. A build tool turns SVG files into paths. It reads the app's `assets/icons/` and the icon-set plugins. The converter is lunasvg or ThorVG, and neither goes into the app (§12, §23).
2. Packaging. Only the icons that the app refers to are packaged. The compiler sees every use (§12).
3. Raster. At run time, each path is rasterized at the device's pixel size into the same alpha atlas as glyphs. It is drawn as a `mask` and coloured in the shader (§12, §11.1).
4. Names. The compiler generates an `Icon` enum from the active set. An unknown name does not compile (§12). The example is `Icon.arrowLeft`. Enumerator naming follows ADR [0001](0001-clang-tidy-baseline.md), decision 10.
5. Duotone. An icon has two layers. Each layer takes its colour from a token (§12).
6. Default set. The default set is Phosphor, through the plugin `icons-phosphor` (§12, §28 decision 6). Other sets are plugins: `icons-lucide`, `icons-tabler` and `icons-material` (§12, §17.4).
7. Gallery. The gallery shows every icon of the active set (§12).

## Consequences

- No font pipeline is needed. Icons share the glyph path in the renderer.
- The conversion reads SVG, which is a parser. §19.1 lists "conversión de SVG" among the fuzz targets, so the converter needs a fuzz target.
- Each icon set adds an enum and its atlas entries. The atlas grows with the number of icons and with each device size that is used.
- The enum is generated, so a rename in a set changes app code at compile time. That is intended.

## Open

- Converter. The proposal allows lunasvg or ThorVG and does not choose. Choose by a test on the sets in use.
- Atlas budget. §9.3 and §22 require budgets per device class. The proposal gives no size and no eviction rule for the atlas.
- Cache key. The proposal does not say how a path is cached by device pixel size, or when it is rasterized.
- Variable axes. §12 lists Material Symbols axes for weight, fill and optical size. A static path per SVG cannot express those axes. The proposal does not say how the icon set handles them.
- Enumerator names. The proposal does not say how a file name becomes an enumerator (for example `arrow-left` to `arrowLeft`), or what happens when two files give the same name.
- Licences. §23 says the licences are checked by the `licenses` gate during F0. Lucide, Tabler and Material Symbols are not verified here.
- Gallery gate. §12 keeps the gallery rule from Argus. The proposal does not name the gate.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §9.3, §11.1, §12, §17.4, §19.1, §22, §23, §28 (decision 6).
- ADR [0025](0025-render-primitives.md), kind `mask`.
- ADR [0001](0001-clang-tidy-baseline.md), decision 10.
- Spike S1: `docs/spikes/s1-render.md`, section Not measured (procedural glyph atlas).
- lunasvg repository, licence MIT: https://github.com/sammycage/lunasvg
- Phosphor Icons homepage repository, licence MIT: https://github.com/phosphor-icons/homepage
- ThorVG licence MIT, secondary source: https://en.wikipedia.org/wiki/Thor_Vector_Graphics
