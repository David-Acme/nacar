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

`GlyphCacheEntry` is 32 bytes per slot: `faceKey`, `glyphId`, `sizeRaw`, the atlas
`x`, `y`, `width`, `height` (16-bit), the bearings (32-bit), then `page`, `plot`,
`subpixel` and `occupied` (8-bit). A `static_assert` in the header holds the 32-byte
bound. `page` is `EMPTY_PAGE` (0xFF) for a zero-size glyph such as a space, which has
no bitmap.

The table is open addressing with linear probing. Deletion uses backward shift
(Knuth, TAOCP vol. 3, section 6.4, Algorithm R), so there are no tombstones and probe
lengths do not grow with churn. The load limit is 3/4: before an insert, the cache
makes room until `count × 4 < slots × 3`. A plot's 2048 slots therefore hold at most
1536 entries.

Slot count, computed from the atlas's active plots:

    slots = nextPow2(activePlots × 2048), at least 64

- It grows when a plot is activated (`growForActivePlots`). It also doubles inside
  `makeTableRoom` when the load limit is reached and no plot can be evicted, up to the
  cap of 131,072 slots (2^17). Past the cap, the result is `text.glyph-cache-full`.
- The table never shrinks. It is sized from the plots in use, not preallocated.

Table size per preset, at 32 bytes per slot:

| Preset | One plot (hello world) | Full atlas |
|---|---|---|
| Desktop, 2048 px pages, 64 plots | 2,048 slots, 64 KiB | 131,072 slots, 4 MiB (the cap) |
| Mobile, 1024 px pages, 16 plots | 2,048 slots, 64 KiB | 32,768 slots, 1 MiB |

Why 2048 slots per plot. At 1024 slots the 3/4 load limit allowed 768 entries per plot,
so the table reached its limit while the plot still had free pixels. Each such
eviction dropped glyphs that could have stayed, and their next use paid a
rasterization again. The earlier miss-path measurement put that at about 48 µs per
glyph (rasterize median 47,953 ns, page-model series, not re-timed in this series).
On the occupancy stream, 101 of 124 desktop evictions and 123 of 254 mobile evictions
were table-driven at 1024 slots. At 2048 slots the table-driven count is 6 on each
preset. The cost is 64 KiB of table per active plot, against 256 KiB of pixels, and
4 MiB instead of 2 MiB for a full desktop atlas. A one-plot hello world pays 64 KiB.

## Lookup and miss path

- `lookup(key)` returns `std::optional<CachedGlyph>` (location, bearings). A hit
  touches the plot the glyph lives on (`atlas.touch`), so the plot is used in the
  current frame.
- `lookupOrRasterize(face, key)` on a miss:
  1. rasterizes with `rasterizeGlyph` into the cache's scratch bitmap. An error is
     returned and nothing is stored or
     counted,
  2. counts the rasterization,
  3. makes table room: while the load limit is reached it evicts the least recently
     used plot, or doubles the table if no plot can be evicted, up to the cap,
  4. a zero-size glyph is stored with `EMPTY_PAGE` and is never evicted,
  5. otherwise allocates in the atlas. If the atlas is full, it evicts one plot and
     retries once. If nothing can be evicted, the result is `text.glyph-cache-full`,
  6. writes the bitmap, sets the entry's page, plot and rectangle, grows the table if
     the allocation activated a plot, and inserts the entry.
- A glyph whose bitmap is larger than one plot (512 × 512) is refused by the atlas
  with `render.atlas-too-large`, and the cache returns that error.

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
  the table reaching its load limit with no way to grow. The second is the
  table-driven eviction. It can happen while the atlas still has room, and at 2048
  slots it is rare (6 per preset on the occupancy stream).

`plotEvictions()` counts evictions for measurement. `entryCount()`, `slotCount()` and
`rasterizations()` report the cache.

## Table sizing measurements

The same occupancy stream (glyphs 0 to 427 at 12 to 48 px, four subpixel buckets, three
passes; see the atlas page) was run at both sizes. The 1024 column is from the earlier
series, with the same bench code and stream. The 2048 column is the committed build.

| Measure | 1024 slots per plot (earlier series) | 2048 slots per plot (committed) |
|---|---|---|
| Desktop evictions, total | 124 | 88 |
| Desktop, forced by the table load limit | 101 | 6 |
| Desktop, forced by a full atlas | 23 | 82 |
| Desktop median plot density at eviction | 78.5 % | 78.9 % |
| Mobile evictions, total | 254 | 216 |
| Mobile, forced by the table load limit | 123 | 6 |
| Mobile, forced by a full atlas | 131 | 210 |
| Mobile median plot density at eviction | 79.3 % | 80.7 % |
| Full desktop atlas, one frame of 16 px glyphs | stopped at 49,152 entries (table cap) with 47 of 64 plots; VmRSS 19,712 kB | all 64 plots, 57,263 entries; VmRSS 26,680 kB |

The table cap at 2^17 slots allows 98,304 entries. The full desktop stream uses 57,263,
so the cap no longer binds before the atlas on that stream.

## Measured

Release preset (`-O2 -DNDEBUG`, LTO), GCC, on the committed build `dca38f7`. Each
figure is the median of five process runs, and each process reports the median of its
own timed repeats. The machine is shared. The series ran at load 14 to 23 on 16 cores.
The A/B below was run afterwards, at load about 11, to separate table size from load.

- Hit, 1,000,000 lookups of warm keys (426 glyphs at 16 px, subpixel 0): 27.09 ns CPU
  on desktop and 26.41 ns on mobile (wall 27.89 and 26.55 ns). That is above the 25 ns
  target under this load. The per-process range was 15.6 to 30.4 ns.
- 10,000 hits in one frame: 0.2500 ms CPU on desktop and 0.2514 ms on mobile (wall
  0.2533 and 0.2540 ms). That is at the 0.25 ms target.
- A/B, interleaved, five rounds at load about 11 (hit mode, same binary structure, only
  the table constant differs):

  | Build | Hit, desktop | Hit, mobile | 10k hits per frame, desktop | 10k hits per frame, mobile |
  |---|---|---|---|---|
  | 2048 slots (`dca38f7`) | 15.42 ns | 15.28 ns | 0.1408 ms | 0.1422 ms |
  | 1024 slots (`823419a`) | 15.03 ns | 15.94 ns | 0.1461 ms | 0.1497 ms |

  At equal load the two builds are within noise. The 27 ns of the loaded series, and
  the 19 ns of the earlier loaded series, are load effects on this shared machine, not
  table size. On this CPU the 1024-slot table exactly fills the 32 KiB L1 data cache,
  and the 2048-slot table does not. The A/B shows no measurable cost from that.
- Churn A, 400 frames, two sets of 9 glyphs alternating (620 px and 640 px letters),
  union 18 plots on a 16-plot mobile atlas, each set about 34 % of the atlas pixels:
  0 `text.glyph-cache-full`, 1,201 plot evictions (301.76 per 100 frames), 3.04
  rasterizations per frame, averaged over the run including the warm-up frames. Each
  frame looks up 9 glyphs. The 1024 and 2048 builds agree exactly here. Exact global
  LRU across pages gave 9.00 per frame and was rejected; see the atlas page.
- Churn B, burst: one frame of 17 distinct glyphs on mobile, 16 accepted, the 17th
  returns `text.glyph-cache-full`, with no evictions.
- Occupancy at eviction: see the atlas page for the density definition and the
  targets. Desktop: median 78.9 %, mean 77.4 %, 84.1 % of evictions at or above 70 %,
  whole-atlas mean at eviction 77.1 %. Mobile: median 80.7 %, mean 79.5 %, 91.7 % at or
  above 70 %, whole-atlas mean 77.1 %.
- Memory, VmRSS, median of five processes. The baseline is the same process after the
  font is loaded, with no glyphs:
  - one glyph: 6,304 kB against a baseline of 5,696 kB, so about 608 kB more. One plot
    is 256 KiB of pixels and 64 KiB of table. The remaining ~290 kB was not isolated.
  - 100 glyphs, one plot: 6,240 kB against a baseline of 5,652 kB, about 588 kB more.
  - full desktop atlas, one frame of 16 px glyphs: 26,680 kB against 5,688 kB, about
    20,992 kB more. That is 16 MiB of pixels and 4 MiB of table, plus about 0.5 MB.
  The proposal's hello-world budget is 15 MB on desktop (§22). The one-glyph and
  100-glyph figures are inside it.
- Miss path: not timed in this series. The 48 µs rasterization figure above is from
  the earlier page-model series and is not a current measurement.

## Allocations

Counted with the global `operator new` counter in `tests/alloc`. The Clang debug and
release builds give the same counts. Each row is a measured window with no Catch2
assertion inside it.

| Path | Measured window | Allocations | Test case |
|---|---|---|---|
| Hit | 40,000 lookups of 40 warm glyphs | 0 | a steady-state hit allocates nothing |
| `takeUploads`, one dirty page | one call, one upload returned | 0 | takeUploads allocates nothing when a page was written |
| `takeUploads`, nothing dirty | 1,000 calls | 0 | takeUploads allocates nothing when no page is dirty |
| Frame of hits and upload take | 1,000 frames of 40 hits | 0 | a frame of hits and an upload take allocates nothing |
| Churn, mobile atlas | 20 frames, 180 lookups, 60 plot evictions, 60 rasterizations | 0 | a steady-state churn frame allocates nothing |

The churn case warms up for 8 frames first. The rasterizer writes into one scratch
`GlyphBitmap` that the cache owns (see `shaping.md`), so its byte vector allocates only
when a glyph larger than any before appears. If the atlas refuses a glyph as too large,
the cache frees the scratch storage, so a refused glyph does not keep its bitmap. Before
the scratch bitmap, the same churn window allocated 60 times, once per rasterization.

The counter sees only `operator new`. FreeType allocates through `malloc`, which this
count does not include. That is not measured here.

## Known limits

- An evicted plot takes all its glyphs with it, including glyphs used in the previous
  frame. Those are rasterized again on their next use (3.04 per frame in the churn
  case). Each re-rasterization renders into the scratch bitmap (see Allocations).
- Table-driven evictions are not zero. The occupancy stream still shows 6 per preset.
- The current-frame rule is the only protection. A frame that needs more plots than the
  atlas holds fails as a whole; the cache does not drop part of the frame.
- A zero-size entry is never evicted, so a table of spaces can only grow, up to the
  cap, and then fails with `text.glyph-cache-full`. A test covers 1,600 space keys,
  which forces the table past the 1,536-entry limit of a 2,048-slot table.
- The occupancy target (median plot density at or above 70 %) is measured at eviction,
  which is not the same moment as the plot first refusing a rectangle. The first
  refusal was not instrumented.
- The hit target (25 ns) was missed in the loaded series and met in the A/B at load
  about 11. The loaded figure is the one to compare against on a quiet machine.

## Tests

- `text-glyph-cache` (54 cases, 13,757 assertions in the `text` binary): creation and
  validation, lookup, rasterize once, face key, the four subpixel buckets as four
  entries with four bitmaps, 12 px and 12.5 px as different entries, a space as a
  zero-size entry, uploaded bytes equal to the rasterized bitmap, rasterize errors
  store nothing, a too-large glyph, table growth past the load limit with 1,600 keys
  (at least 4,096 slots, every entry reachable), zero-size keys growing the table past
  1,536 entries, the load limit evicting one plot at 1,537 entries, a glyph evicting a
  stale plot in a one-plot atlas, a current-frame plot never evicted
  (`text.glyph-cache-full`), a hit protecting its plot, the least recently used plot
  evicted among four, a miss landing in the hot plot with room while the cold plot below
  it stays cold (the index-order starvation test), alternating churn sets on mobile for
  six cycles, a 17-glyph frame that fills the atlas, and one upload per dirty plot.
- `glyph-cache-alloc` (6 cases, 673 assertions in `nacar-test-glyph-cache-alloc`): the
  allocation counter sees an allocation; a steady-state hit allocates nothing;
  `takeUploads` allocates nothing with a dirty page and nothing without one; a frame of
  hits and an upload take allocates nothing; a steady-state churn frame allocates
  nothing. The glyph font is embedded as `glyphCacheAllocFonts`.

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

- Colour emoji. A glyph cache for colour glyphs needs an RGBA page or a second cache.
  Not designed.
- SDF text. Not designed.
- Glyphs larger than one plot (512 × 512). A separate path is needed, not designed here.
