# nacar::render alpha atlas

Module `render-atlas`: `src/render/atlas/{shelf-packer,atlas,atlas-errors}.{hxx,cc}`,
namespace `nacar::render`, layer L2. It depends on nothing outside `base-error`.
It is private for now. It holds 8-bit coverage (R8) pages that the glyph cache
and, later, icons write into. Proposal §14.2 asks for one alpha atlas shared by
glyphs and icons, at device pixel size, with 4 subpixel positions. This module
is the allocator and the page store. It does not know about fonts.

## Config and presets

`AtlasConfig{pageSize, maxPages, padding}` is checked by `Atlas::create`:

| Field | Range | Error |
|---|---|---|
| `pageSize` | power of two, 256 to 4096 | `render.atlas-config-invalid` |
| `maxPages` | 1 to 16 (`MAX_ATLAS_PAGES`) | `render.atlas-config-invalid` |
| `padding` | 0 to 32 | `render.atlas-config-invalid` |

Two presets:

| Preset | Page | Pages | Worst case pixels |
|---|---|---|---|
| `DESKTOP_ATLAS_CONFIG` `{2048, 4, 1}` | 4 MiB | 4 | 16 MiB |
| `MOBILE_ATLAS_CONFIG` `{1024, 4, 1}` | 1 MiB | 4 | 4 MiB |

Pages are allocated on first use, so resident memory follows use and the cap
bounds the worst case. The worst case matters against the budgets in proposal
§22: RSS for "hello world" is at most 15 MB on desktop and 25 MB on Android
mid-low. A desktop atlas with every page touched (16 MiB, plus the 2 MiB glyph
table) is over the desktop budget on its own. The 4-page cap is a judgement
that this only happens under heavy text. It is listed as an open decision.

## Shelf packer

`ShelfPacker` is one page's allocator. It follows the bucketed shelf idea from
WebRender (see Sources):

- A rectangle's height is rounded up to a bucket, `ceil(h / 4) * 4`
  (`BUCKET_STEP = 4`). Rectangles of similar height share shelves, so one
  tall glyph does not waste the rows of many short ones.
- A rectangle goes on the first open shelf of its bucket with room for its width
  and height. If there is none, a new shelf opens at the next free row. Shelves
  open top to bottom.
- `padding` pixels separate rectangles on a shelf and shelves from each other.
  No padding is added after the last rectangle at the page edge. A rectangle
  must satisfy `x + w <= pageSize` and `y + h <= pageSize`.
- A zero or oversized request is refused by the packer. `Atlas::allocate`
  handles those cases first.

The allocator never returns overlapping or out-of-bounds rectangles. Seeded
property tests check this (see Tests).

## Atlas

- `allocate(width, height)` returns `Result<AtlasLocation>`. A zero-size request
  returns `NO_PAGE` with no space used. A request larger than a page is
  `render.atlas-too-large`. Otherwise it is first fit over the pages in use. A
  new page opens only when the pages in use have no room and `maxPages` allows.
  If nothing fits it is `render.atlas-full`.
- `write(location, AtlasBitmap{pitch, pixels})` copies rows into the page. It
  checks the location against the page bounds, `pitch >= width`, and
  `pixels.size() == (height - 1) * pitch + width`. A bad write is
  `render.atlas-invalid-write`. The check does not prove the location was
  allocated; that is the caller's contract.
- Each page keeps one dirty rectangle, the union of its writes. `takeUploads()`
  returns at most one `AtlasUpload` per page, in page order, from a fixed array
  of 16 entries. It resets the dirty state. It does not allocate.
- `clearPage(page)` resets the page's packer and dirty state. Pixel bytes are not
  zeroed. The glyph cache drops every location on that page first, so no stale
  pixel is read. A page index past the page count is `render.atlas-invalid-page`.

Only whole pages are freed. There is no per-rectangle free (see Not decided).

## Errors

`render.atlas-config-invalid`, `render.atlas-too-large`, `render.atlas-full`,
`render.atlas-invalid-page`, `render.atlas-invalid-write`, defined in
`render/atlas/atlas-errors.hxx` as `render_errors::*`.

## Measured

Release build, `-O2 -DNDEBUG`, GCC, median of 5 runs. Machine load was 15 to 35
on 16 cores during the runs. See the glyph cache page for the lookup numbers.

- Occupancy as the brief defines it (used ÷ page area) after inserting every glyph of
  `tests/data/fonts/nacar-test-sans.ttf` at 12, 14, 16, 24 and 32 px with all four
  subpixel buckets (8,560 keys, 979,334 px of glyph bitmaps):
  - desktop: one page in use, density 23.35 %. The set does not fill a 2048 px page,
    so the literal figure is below the 70 % target. This is a property of the set and
    the preset, not of the packer.
  - mobile: two pages in use, literal figure 46.70 %, also below the 70 % target.
    Page 0 is 74.12 % dense (777,171 px) and page 1 holds the remaining 19.28 %
    (202,163 px).
  - Page 0, which took most of the glyphs, is 74.12 % dense. That is the density of the
    fuller page for this set. It is not a guaranteed figure for a full page.
- Allocation (per glyph bitmap, median of 5 runs): `allocate` + `write` 282 ns
  (range 203 to 305 ns across runs, final series at commit 61aec18).
  Rasterizing dominates the miss path (see the glyph cache page).

## Tests

- `render-atlas` (37 cases): presets and ranges, zero size, exact page size, one
  pixel too large, lazy page creation, full, `clearPage` and reuse, invalid page,
  writes (copy, exact length, zero size, invalid writes), dirty union, `takeUploads`
  reset and order, a cleared page reporting only later writes.
- `render-atlas-property` (2 cases): seeded random requests, up to 200 per case.
  `PACKER_SEED = 0x5EED0001` checks the packer and `ATLAS_SEED = 0x5EED0002` checks
  the atlas. Both check no overlap, padding between rectangles, and bounds.
- `render-atlas-shelf-packer` cases, in the same binary, cover the bucket
  rounding, the flush bottom edge, and the three-rectangle padding case.

Coverage and mutants are in the report, not repeated here.

## Sources

- Mozilla, "Improving texture atlas allocation in WebRender" (2021-02-04),
  bucketed shelves, buckets freed only when all their rectangles are, poor for large
  items: https://mozillagfx.wordpress.com/2021/02/04/improving-texture-atlas-allocation-in-webrender/
- Servo WebRender, `texture_pack::BucketedShelfAllocator` documentation:
  https://doc.servo.org/webrender/texture_pack/struct.BucketedShelfAllocator.html
- stb_rect_pack.h, skyline packing, MIT or Unlicense (public domain). Read for the
  comparison only; not used: https://github.com/nothings/stb/blob/master/stb_rect_pack.h
- Internal: proposal §9.3 and §22 (budgets), §14.2 (shared alpha atlas, 4
  subpixel positions).

No third-party code is used. The allocator is written for this module, and there
is no new dependency.

## Not decided

- Colour emoji pages (COLR, CBDT, sbix). An RGBA page or a second atlas is not
  designed. Proposal §14.2 says coverage is checked in S2.
- SDF text. A distance-field page format is not designed.
- Per-rectangle free. The allocator frees whole pages only. Under a working set
  that rotates through sizes, this is the limit measured in the glyph cache page.
