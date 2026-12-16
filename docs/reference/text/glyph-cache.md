# nacar::text glyph cache

Module `text`: `src/text/glyph-cache.{hxx,cc}` and `src/text/glyph-cache-errors.hxx`,
namespace `nacar::text`, layer L3. It depends on `render-atlas` for the pages and
plots, and on `rasterize-glyph` for the bitmaps. It is private for now. It maps a
glyph key to a location in the alpha atlas and rasterizes on a miss.

## Key

`GlyphKey{faceKey, glyphId, sizeRaw, subpixel}`:

- `faceKey`: a caller-assigned `std::uint32_t` that identifies the font face.
- `glyphId`: the font's glyph index.
- `sizeRaw`: the pixel size in 26.6 fixed point, so 12 px is 768 and 12.5 px is 800.
  Different sizes are different entries.
- `subpixel`: 0 to 3. The caller computes it as `floor(fract(x) * 4)` from the pen
  position. The rasterizer shifts the outline by `subpixel / 4` px (see
  `shaping.md`). One glyph at four phases is four entries.

The caller snaps `y` to whole device pixels, as the brief specifies.

## Entries and table

`GlyphCacheEntry` is 32 bytes: `faceKey`, `glyphId`, `sizeRaw`, the atlas `x`, `y`,
`width`, `height` (16-bit), the bearings (32-bit), then `page`, `plot`, `subpixel` and
`occupied` (8-bit). A `static_assert` in the header holds the 32-byte bound. `page`
is `EMPTY_PAGE` (0xFF) for a zero-size glyph such as a space, which has no bitmap.

The table is open addressing with linear probing. Deletion uses backward shift
(Knuth, TAOCP vol. 3, section 6.4, Algorithm R), so there are no tombstones and probe
lengths do not grow with churn. The load limit is 3/4: before an insert, the cache
makes room until `count × 4 < slots × 3`.

Slot count, computed from the atlas's active plots:

    slots = nextPow2(activePlots × 1024), at least 64

- It grows when a plot is activated (`growForActivePlots`). It also doubles inside
  `makeTableRoom` when the load limit is reached and no plot can be evicted, up to
  65,536 slots (2 MiB). Past that, the result is `text.glyph-cache-full`.
- The table never shrinks.
- Cost: 1024 slots is 32 KiB per active plot. A full desktop atlas (64 plots) is
  65,536 slots, 2 MiB. A full mobile atlas (16 plots) is 16,384 slots, 512 KiB.
- The table is sized from the plots in use, not preallocated. A hello-world UI
  with one plot has a 32 KiB table.

Why 1024 slots per plot: the table costs 32 KiB per plot, against 256 KiB of pixels.
With the 3/4 load limit, 1024 slots hold at most 768 entries per plot. That is a
judgement, not a measured optimum. For small glyphs it is the binding limit, so the
table experiment below compares it with 2048 slots.

## Lookup and miss path

- `lookup(key)` returns `std::optional<CachedGlyph>` (location, bearings). A hit
  touches the plot the glyph lives on (`atlas.touch`), so the plot is used in the
  current frame.
- `lookupOrRasterize(face, key)` on a miss:
  1. rasterizes with `rasterizeGlyph`. An error is returned and nothing is stored or
     counted,
  2. counts the rasterization,
  3. makes table room: while the load limit is reached it evicts the least recently
     used plot, or doubles the table if no plot can be evicted, up to the cap,
  4. a zero-size glyph is stored with `EMPTY_PAGE` and is never evicted,
  5. otherwise allocates in the atlas. If the atlas is full, it evicts one plot and
     retries once. If nothing can be evicted, the result is `text.glyph-cache-full`,
  6. writes the bitmap, sets the entry's page, plot and rectangle, grows the table if
     the allocation activated a plot, and inserts the entry.
- A glyph whose bitmap is larger than one plot is refused by the atlas with
  `render.atlas-too-large`, and the cache returns that error.

`takeUploads()` forwards the atlas uploads, one per dirty plot.

## Frames and eviction

`beginFrame()` starts a new frame in the atlas. The eviction unit is the plot, so
the cache never drops part of a plot:

- The atlas picks the victim plot (least recently used in its page, oldest across
  pages; see the atlas page). The cache removes every entry on that plot by scanning
  the table and erasing with backward shift, then counts the eviction in
  `plotEvictions()`.
- A plot used in the current frame is never evicted. If a frame needs more plots than
  the atlas holds, it fails with `text.glyph-cache-full`.
- Two things force an eviction: an atlas allocation that finds every plot full, and
  the table reaching its load limit. Both use the same least-recently-used rule.
  A table-driven eviction can happen while the atlas still has room.

`plotEvictions()` counts evictions for measurement. `entryCount()`, `slotCount()` and
`rasterizations()` report the cache.

## Table experiment (decision for the auditor)

On the occupancy stream (glyphs 0 to 427 at 12 to 48 px, four subpixel buckets, three
passes; see the atlas page), most evictions were forced by the table, not by a full
atlas: 101 of 124 on desktop and 123 of 254 on mobile at 1024 slots per plot.

A scratch copy was built with 2048 slots per plot and a cap of 2^17 slots. It was not
committed; the source keeps 1024 until the auditor decides.

| Measure | 1024 slots (committed) | 2048 slots (scratch) |
|---|---|---|
| Desktop evictions, table-driven + atlas-full | 124 = 101 + 23 | 88 = 6 + 82 |
| Mobile evictions, table-driven + atlas-full | 254 = 123 + 131 | 216 = 6 + 210 |
| Desktop median plot density at eviction | 78.5 % | 78.9 % |
| Mobile median plot density at eviction | 79.3 % | 80.7 % |
| Desktop whole-atlas use at eviction, mean | 68.3 % | 77.1 % |
| Mobile whole-atlas use at eviction, mean | 64.8 % | 77.1 % |
| Full desktop atlas, 64 plots: table | 65,536 slots, 2 MiB | 131,072 slots, 4 MiB |
| Full desktop atlas, 64 plots: VmRSS | not reached (table cap) | 26,216 kB, 57,263 entries |

The trade is 2 MiB more table at a full desktop atlas, against the atlas filling
before the table does. The per-plot densities are about the same in both columns;
the whole-atlas use at eviction shows the difference. The 1024 density and share
figures are on the atlas page; the 2048 densities are the scratch run's medians.

## Measured

Release build, GCC, `-O2 -DNDEBUG`. Five process runs per figure, each process
taking the median of its own timed repeats. The machine was shared, with load between
13 and 22 on 16 cores, so the wall-clock spread is wide. The figures below are the
median of the five processes, from the final series on the committed code (1024 slots
per plot).

- Hit, 1,000,000 lookups of warm keys: 19.03 ns CPU per lookup on desktop and
  19.19 ns on mobile (wall 19.14 and 19.34 ns). Target 25 ns, met on both presets.
  The per-process CPU medians ranged from 16.43 to 26.12 ns on desktop and from 15.35
  to 24.55 ns on mobile.
- 10,000 hits in one frame: 0.2125 ms CPU on desktop and 0.2406 ms on mobile
  (wall 0.2144 and 0.2429 ms). Target 0.25 ms, met on both presets. The per-process
  range was 0.148 to 0.264 ms on desktop and 0.151 to 0.246 ms on mobile.
- Churn, 400 frames, two sets of 9 glyphs alternating (620 px and 640 px letters),
  union 18 plots on a 16-plot mobile atlas, each set about 34 % of the atlas pixels:
  0 `text.glyph-cache-full`, 1,201 plot evictions (301.76 per 100 frames), 3.04
  rasterizations per frame, averaged over the run including the warm-up frames. Each
  frame looks up 9 glyphs. Exact global LRU across pages gave 9.00 per frame (3,584
  evictions) and was rejected; see the atlas page.
- Burst, one frame of 17 distinct glyphs on mobile: 16 accepted, the 17th returns
  `text.glyph-cache-full`, with no evictions.
- Occupancy and packing density: see the atlas page.
- Memory (VmRSS, median of five processes, after the font is loaded; that
  baseline is 5.06 to 5.31 MB):
  - one glyph: 5,732 kB (one plot: 256 KiB of pixels, 1024 slots, 32 KiB table),
  - 100 glyphs: 5,768 kB (one plot),
  - full atlas, desktop, one frame of a 16 px glyph stream: 19,712 kB, with 47 of 64
    plots active and 12,320,768 pixel bytes. The run stopped at 49,152 entries, the
    table cap, before the atlas was full (see Known limits).
  - full atlas, 2048-slot scratch run: 26,216 kB (64 plots, 16 MiB of pixels,
    131,072 slots).
  The proposal's hello-world budget (§22) is 15 MB on desktop. The one-glyph and
  100-glyph figures are inside it. The full-atlas figures are not a hello-world case.
- Miss path: not timed in this series. Earlier page-model miss figures
  (rasterize 47,953 ns, allocate and write 282 ns) are from a different design and are
  not reported as current.

## Known limits

- The table cap binds before the atlas for small glyphs. At 1024 slots per plot the
  2^16-slot cap allows 49,152 entries. A single frame of 16 px glyphs stopped at 47 of
  64 plots. Table-driven evictions were 101 of 124 on desktop and 123 of 254 on mobile
  on the occupancy stream (see the table experiment).
- An evicted plot takes all its glyphs with it, including glyphs that were used in the
  previous frame. Those are rasterized again on their next use (3.04 per frame in the
  churn case).
- The current-frame rule is the only protection. A frame that needs more plots than the
  atlas holds fails as a whole; the cache does not drop part of the frame.
- A zero-size entry is never evicted, so a table of spaces can only grow, up to the
  cap, and then fails with `text.glyph-cache-full`. A test covers 800 space keys.
- The occupancy target (median plot density at or above 70 %) is measured at eviction,
  which is not the same moment as the plot first refusing a rectangle. The first
  refusal was not instrumented.

## Tests

- `text-glyph-cache` (54 cases, 7,389 assertions in the `text` binary): creation
  and validation, lookup, rasterize once, face key, the four subpixel buckets as four
  entries with four bitmaps, 12 px and 12.5 px as different entries, a space as a
  zero-size entry, uploaded bytes equal to the rasterized bitmap, rasterize errors
  store nothing, a too-large glyph, table growth to 800 keys (at least 2048 slots),
  zero-size keys growing the table, the load limit evicting one plot at 769 entries,
  a glyph evicting a stale plot in a one-plot atlas, a current-frame plot never
  evicted (`text.glyph-cache-full`), a hit protecting its plot, the least recently
  used plot evicted among four, a miss landing in the hot plot with room while the cold
  plot below it stays cold (the index-order starvation test), alternating churn sets
  on mobile for six cycles, a 17-glyph frame that fills the atlas, and one upload per
  dirty plot.

## Sources

- Skia, `src/gpu/graphite/DrawAtlas.cpp` and `src/gpu/ganesh/GrDrawOpAtlas.h` at commit
  f7ff1808d82c4807788ded2a2260152d7596a4d1. The plot model and the generation bump
  on eviction are from these files (URLs in the atlas page).
- Knuth, The Art of Computer Programming vol. 3, section 6.4, Algorithm R (linear
  probing deletion). Cited from memory; not fetched in this session.
- FreeType reference: `FT_Outline_Translate` and `FT_LOAD_NO_BITMAP`. Not fetched in
  this session; the calls match the FreeType 2.15 headers in the Conan package.
- Search results on Skia's strike cache and GPUI's atlas were read. They are
  third-party and were not verified against source, so they are not relied on.

## Not decided

- Table size per plot: 1024 slots (committed) or 2048 slots (table experiment). The
  choice moves the full-desktop table between 2 MiB and 4 MiB. Left to the auditor.
- Colour emoji. A glyph cache for colour glyphs needs an RGBA page or a second cache.
  Not designed.
- SDF text. Not designed.
- Glyphs larger than one plot (512 × 512). A separate path is needed, not designed here.
