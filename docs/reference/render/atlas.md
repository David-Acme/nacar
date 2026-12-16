# nacar::render alpha atlas

Module `render-atlas`: `src/render/atlas/{shelf-packer,atlas,atlas-errors}.{hxx,cc}`,
namespace `nacar::render`, layer L2. It depends on nothing outside `base-error`.
It is private for now. It holds 8-bit coverage (R8) pages that the glyph cache
and, later, icons write into. Proposal §14.2 asks for one alpha atlas shared by
glyphs and icons, at device pixel size, with 4 subpixel positions. This module
is the allocator, the eviction unit and the page store. It does not know about fonts.

## Model: pages of plots

A page is a square of `pageSize` pixels, split into a grid of square plots of
`plotSize` pixels. The plot is the unit that is allocated, evicted and uploaded.
Each plot has its own shelf packer in plot-local coordinates, a last-used frame,
a use sequence number, a generation, its CPU pixel bytes and one dirty rectangle.

The design follows Skia's `GrDrawOpAtlas` and Graphite's `DrawAtlas` (see
Sources): plots in a grid, a plot locator of page, plot and generation, a
generation that changes on eviction, and "in use this frame" decided by a stamp.

`AtlasConfig{pageSize, maxPages, padding = 1, plotSize = 512}` is checked by
`Atlas::create`:

| Field | Range | Error |
|---|---|---|
| `pageSize` | power of two, 256 to 4096 | `render.atlas-config-invalid` |
| `maxPages` | 1 to 16 (`MAX_ATLAS_PAGES`) | `render.atlas-config-invalid` |
| `padding` | 0 to 32 | `render.atlas-config-invalid` |
| `plotSize` | power of two, 64 to `pageSize` | `render.atlas-config-invalid` |
| `pageSize / plotSize` | at most 4 (so at most 16 plots per page) | `render.atlas-config-invalid` |

Presets:

| Preset | Page | Plots per page | Pages | Plots | Pixel bytes if all active |
|---|---|---|---|---|---|
| `DESKTOP_ATLAS_CONFIG` `{2048, 4, 1, 512}` | 2048 px | 16 | 4 | 64 | 16 MiB |
| `MOBILE_ATLAS_CONFIG` `{1024, 4, 1, 512}` | 1024 px | 4 | 4 | 16 | 4 MiB |

### Why 512 px plots

- A plot is the eviction and upload unit, so it trades eviction granularity
  against bookkeeping. 512 gives 16 plots per 2048 px page and 4 per 1024 px page,
  the same count per page on both presets.
- A plot of 512 x 512 R8 is 256 KiB. The glyph table adds 64 KiB per active plot
  (2048 slots of 32 bytes), so a hello-world UI with one plot pays 320 KiB. It touches
  one plot, not a whole 4 MiB page. Measured RSS is in the glyph cache page.
- 256 px plots would need 64 per desktop page, above the cap of 16 that keeps the
  per-page arrays small. 1024 px plots cost 1 MiB for the first glyph, which is
  the wrong trade against the §22 hello-world budget.
- A glyph whose bitmap is larger than one plot is refused (see Largest glyph).
  512 accepts the text sizes the measured sets use (600 px letters are 437 px
  tall and at most 402 px wide). Only 256 and 1024 were compared on paper; they
  were not measured, because 256 is excluded by the cap above.

### Largest glyph

The largest bitmap the atlas accepts is `plotSize x plotSize`, that is 512 x 512.
A larger request is `render.atlas-too-large`. Glyphs that large (very large
display text) are out of scope for this module; see Not decided.

## Allocation

`allocate(width, height)` returns `Result<AtlasLocation>`:

1. A zero-size request returns `NO_PAGE` and activates nothing.
2. A request with a side larger than `plotSize` is `render.atlas-too-large`.
3. Active pages in index order. Within a page, active plots in recency order,
   most recently used first. The first plot with room takes the rectangle, and
   that plot is touched.
4. Never-used plots of active pages, in index order. Activating a plot allocates
   its pixel bytes once (`plotSize²`, zeroed). It is kept for reuse.
5. A new page, if fewer than `maxPages` exist. Its plot 0 is activated.
6. Otherwise `render.atlas-full`. The glyph cache then evicts a plot and retries.

Steps 3 and 4 are why misses land in the hot plots and cold plots stay cold. A
test shows a miss going to the most recently used plot that has room, not to
the lowest index. An index-order variant fails it (see Tests).

## Eviction

`evictLeastRecentlyUsedPlot()` returns the plot to reuse, or `nullopt` if every
active plot was used in the current frame. A plot is a candidate only when its
last-used frame is older than the current frame.

- Within each page, the candidate is the least recently used plot, by use sequence.
- Across pages, the candidate with the oldest last-used frame wins. Ties go to the
  lower page index.
- The victim's packer is reset, its dirty state is cleared, its generation
  increases by one, and it is touched. The touch makes it used in the current
  frame, so one frame cannot evict the same plot twice. Its pixel bytes are kept.

The glyph cache drops the victim's entries (see the glyph cache page). The atlas
does not know about glyphs.

Exact global LRU, by use sequence across all pages, was measured and rejected. On
the churn case (two sets of 9 glyphs alternating, union 18 plots on a 16-plot
atlas) it re-rasterized every glyph in every frame: 9.00 per frame against 3.04
for the per-page policy above. Its ordering loses the frame-level tie that keeps
part of the working set. This is recorded here so nobody reverts to it without
measuring the churn case again.

## Use and recency

`touch(page, plot)` stamps the plot's last-used frame and takes a new use
sequence number. It does not move anything in a list. Allocation sorts the plots
of a page by use sequence at the moment of a miss. A miss is far rarer than a
hit, so the cost is paid only when needed. A hit costs two stores.

## Writes and uploads

- `write(location, AtlasBitmap{pitch, pixels})` checks that the location lies in its
  plot, that `pitch >= width`, and that `pixels.size() >= (height - 1) * pitch + width`.
  It copies rows into the plot's bytes and widens the plot's dirty rectangle to
  cover the write. A bad write is `render.atlas-invalid-write`. A page or plot index
  out of range is `render.atlas-invalid-page`.
- `takeUploads()` returns one `AtlasUpload` per dirty plot, in page and plot
  order. Each has the page, the plot's origin in the page, the plot-local dirty
  rectangle, a pitch equal to `plotSize`, and a view of the plot's bytes. It clears
  the dirty state. It does not allocate. Writes into two plots never merge.
- Evicting a dirty plot clears its dirty state, so the pending upload is dropped.

## Table sizes and memory

`pixelBytes()` is `activePlots × plotSize²`. A page is created on first use, and
its plots' packers are created with it. A plot's pixel bytes are allocated when the
plot is first activated, not at page creation. Each packer reserves `plotSize / 4`
shelf records (128 for 512 px). A shelf record is 12 bytes, so the reservation is
1.5 KiB per plot and 24 KiB per 16-plot page. The glyph table is not part of the
atlas, but it costs 64 KiB per active plot at 2048 slots (glyph cache page).

## Errors

`render.atlas-config-invalid`, `render.atlas-too-large`, `render.atlas-full`,
`render.atlas-invalid-page`, `render.atlas-invalid-write`, defined in
`render/atlas/atlas-errors.hxx` as `render_errors::*`.

## Shelf packer

`ShelfPacker` is one plot's allocator, in plot-local coordinates:

- A rectangle's height is rounded up to a bucket, `ceil(h / 4) * 4`
  (`BUCKET_STEP = 4`). Rectangles of similar height share shelves.
- A rectangle goes on the first open shelf of its bucket with room. Otherwise a
  new shelf opens at the next free row.
- `padding` pixels separate rectangles on a shelf and shelves from each other.
  No padding follows the last rectangle at the plot edge. A rectangle satisfies
  `x + w <= size` and `y + h <= size`.
- `reset()` empties the packer and keeps its capacity.

Seeded property tests check that placed rectangles never overlap or leave their
plot, and keep the padding (see Tests).

## Measured

Release preset (`-O2 -DNDEBUG`, LTO), GCC, committed build `dca38f7`. Occupancy,
churn, burst and fill are from its five-pass series; the occupancy figures are
identical in all five passes. The machine was shared, with load between 14 and 23 on
16 cores. See the glyph cache page for the lookup, memory and A/B numbers.

- Occupancy at eviction (plot density when it is taken, 512 px; key stream of glyphs
  0 to 427, sizes 12 to 48 px, four subpixel buckets, three passes of 63,048 lookups
  each, per preset): desktop 88 plot evictions, median plot density 78.9 %, mean
  77.4 %, 84.1 % of evictions at or above 70 %. Mobile 216 evictions, median 80.7 %,
  mean 79.5 %, 91.7 % at or above 70 %. Target: median at or above 70 %, met on both
  presets.
- Cause of each eviction: at 2048 slots per plot, 6 of the 88 desktop and 6 of the 216
  mobile evictions were forced by the glyph table's load limit while the atlas still
  had room. The rest were atlas-full. At 1024 slots the table forced 101 of 124 and
  123 of 254, which is why the table was doubled (see the glyph cache page).
- Whole atlas at eviction time (all plot bytes in use ÷ active plots, averaged over
  the evictions): 77.1 % on both presets, with 2048-slot glyph tables. The 1024-slot
  figures were 68.3 % desktop and 64.8 % mobile.
- Old figure, same insertion set (8,560 keys: glyphs 0 to 427 at 12, 14, 16, 24, 32 px,
  four subpixel buckets; 979,334 px of bitmaps). The page-model report gave used ÷
  area of the pages in use: 23.35 % (desktop, one 2048 px page), 46.70 % (mobile,
  two 1024 px pages), and page 0 at 74.12 %. New figures for the same set, run with
  the same bitmaps (979,334 px, identical): six active plots on both presets.
  Used ÷ area of the active plots: 62.26 %. Median plot density: 65.0 % desktop,
  71.4 % mobile. Used ÷ area of the whole atlas: 5.8 % desktop (of 64 plots) and
  23.3 % mobile (of 16). The new per-plot figure is the comparable one, because
  the denominator is the plots in use, as the old figure's was the pages in use.
- Churn, 400 frames, two sets of 9 glyphs alternating (each glyph at 620 or 640 px,
  one plot each; union 18 plots on a 16-plot mobile atlas; each set uses 34 % of
  the atlas pixels): 0 `text.glyph-cache-full`, 1,201 plot evictions (301.76 per 100
  frames), 3.04 re-rasterizations per frame on average over the run.
- Burst, one frame of 17 glyphs on mobile: 16 accepted, the 17th is
  `text.glyph-cache-full`, with no evictions. That is the correct result.
- Allocation (the miss path, plot-level): not separately timed in this series; the
  glyph cache page gives the whole miss path.

## Tests

- `render-atlas` (36 cases, 343 assertions, including the shelf packer cases):
  presets and ranges, defaults, zero size, one plot too large, lazy activation,
  index-order activation, the miss placed in the most recently used plot with room,
  the full desktop atlas (64 plots) and mobile (16), eviction by oldest stamp,
  eviction within a page by least recent use (not the most recent plot),
  current-frame plots never evicted, generation bumps, pixel storage kept after
  eviction, a dirty plot's upload dropped on eviction, write bounds and invalid
  writes, uploads per dirty plot with origin, dirty rectangle, stride and bytes,
  and `takeUploads` when nothing was written.
- `render-atlas-property` (2 cases, seeded): `PACKER_SEED = 0x5EED0001` checks the
  packer; `ATLAS_SEED = 0x5EED0002` replays up to 300 random operations (allocate,
  begin frame, touch, evict) against a model. The model checks that rectangles lie
  in their plot, keep the padding within a plot, that a plot used this frame is not
  evicted, that the victim has the oldest stamp, that generations advance, and
  that active plot counts and pixel bytes agree.

## Sources

- Skia, `src/gpu/graphite/DrawAtlas.cpp` at commit f7ff1808d82c4807788ded2a2260152d7596a4d1.
  Plot grid per page, plot locator (page, plot, generation), per-page list with use
  moved to the front, the allocation order, and eviction only of plots not used in
  the current flush. Read in full:
  https://skia.googlesource.com/skia/+/f7ff1808d82c4807788ded2a2260152d7596a4d1/src/gpu/graphite/DrawAtlas.cpp?format=TEXT
- Skia, `src/gpu/ganesh/GrDrawOpAtlas.h` at the same commit. Generation bumped on
  eviction, glyph entries store the generation, `setLastUseToken` moves a plot to the
  front. Read in full:
  https://skia.googlesource.com/skia/+/f7ff1808d82c4807788ded2a2260152d7596a4d1/src/gpu/ganesh/GrDrawOpAtlas.h?format=TEXT
- Mozilla, "Improving texture atlas allocation in WebRender" (2021-02-04), bucketed
  shelves: https://mozillagfx.wordpress.com/2021/02/04/improving-texture-atlas-allocation-in-webrender/
- Servo WebRender, `texture_pack::BucketedShelfAllocator` documentation:
  https://doc.servo.org/webrender/texture_pack/struct.BucketedShelfAllocator.html
- stb_rect_pack.h, MIT or Unlicense. Read for comparison only, not used:
  https://github.com/nothings/stb/blob/master/stb_rect_pack.h
- Internal: proposal §9.3 and §22 (budgets), §14.2 (shared alpha atlas, 4 subpixel
  positions).

The plot model was taken from the Skia sources above. The code is written for
this module. There is no third-party code and no new dependency.

## Known limits

- A plot is taken whole. Freeing a rectangle inside a plot is not supported.
- A glyph bitmap larger than one plot is refused.
- A frame whose glyphs need more plots than the atlas holds fails with
  `text.glyph-cache-full`, because a plot used in the current frame is never
  evicted. Its glyphs are not dropped half way through.

## Not decided

- Colour emoji pages (COLR, CBDT, sbix). An RGBA page or a second atlas is not
  designed. Proposal §14.2 says coverage is checked in S2.
- SDF text. A distance-field page format is not designed.
- Per-rectangle free inside a plot, or a plot size other than 512 chosen by
  measurement (256 is excluded by the cap of 16 plots per page; 1024 was not
  measured).
- Glyphs larger than one plot. The largest accepted bitmap is 512 x 512; a larger
  glyph needs a separate path (tiling, or a direct upload), not designed here.
