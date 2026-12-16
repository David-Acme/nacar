# nacar::text glyph cache

Module `text`: `src/text/glyph-cache.{hxx,cc}` and `src/text/glyph-cache-errors.hxx`,
namespace `nacar::text`, layer L3. It depends on `render-atlas` for the pages and on
`rasterize-glyph` for the bitmaps. It is private for now. It maps a glyph key to a
location in the alpha atlas and rasterizes on a miss.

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

`GlyphCacheEntry` is 32 bytes: 31 bytes of fields (`faceKey`, `glyphId`, `sizeRaw`,
the atlas `x`, `y`, `width`, `height`, the bearings, `page`, `subpixel`,
`occupied`), padded to 32. A `static_assert` in the header holds that bound.

The table is open addressing with linear probing. Its slot count is a power of
two:

    slots = nextPow2(maxPages * pageSize^2 / 256), at least 64

The desktop preset gives 65,536 slots (2 MiB). The mobile preset gives 16,384 slots
(512 KiB). The divisor 256 is a judgement: one entry per 256 px of atlas. At that
size the 49,152 entries allowed by the 3/4 load limit bind before the atlas does
for 12 to 32 px text, where the measured average glyph bitmap is about 115 px.
That is a deliberate choice to keep the table at 2 MiB. It is not measured against
a larger UI, so it is revisited there.

The load limit is 3/4. An insert evicts pages until the next entry keeps the table
under it. Deletion uses backward shift (Knuth, TAOCP vol. 3, section 6.4,
Algorithm R), so there are no tombstones and probe lengths do not grow with
churn.

## Lookup and miss path

- `lookup(key)` returns `std::optional<CachedGlyph>`. A hit marks the page as used
  in the current frame.
- `lookupOrRasterize(face, key)` on a miss:
  1. rasterizes with `rasterizeGlyph` (errors are returned and nothing is stored),
  2. makes table room, evicting if the load limit is reached,
  3. a zero-size glyph (a space) is stored with `NO_PAGE` and never evicted,
  4. otherwise allocates, retrying once after evicting a page if the atlas says it is full,
  5. writes the bitmap and inserts the entry.

`takeUploads()` forwards the atlas uploads for the renderer.

## Frames and eviction

`beginFrame()` increments the frame counter. Each page records the last frame in
which a hit or a write touched it. Eviction is least recently used at page
granularity:

- Only pages with entries, and not used in the current frame, are candidates. A page
  used in the current frame is never evicted.
- The chosen page is cleared in the atlas first, then its entries are removed with
  backward shift, then its stamp is reset and `pageEvictions()` increases.
- If no page is a candidate, the result is `text.glyph-cache-full`. So is a table
  that is over the load limit and holds only zero-size entries, which are never evicted.

`pageEvictions()` counts evictions for measurement. `entryCount()` and `slotCount()`
report the table.

## Measured

Release build, `-O2 -DNDEBUG`, GCC, median of 5 process runs. Each process run takes
the median of its own 5 timed repeats. The figures are from the final series, on
the code at commit 61aec18, with the machine load at 16 to 20 on 16 cores. Series
run earlier, under heavier load, are not compared with these numbers.

- Hit, 1,000,000 lookups, median of 5 runs per lookup (desktop table, 2048 px x 4 pages):
  21.53 ns CPU time, 23.22 ns wall. Mobile (1024 px x 4 pages): 22.52 ns CPU time,
  23.46 ns wall. Target 25 ns, met on both clocks for both presets. The per-run CPU
  medians ranged from 21.06 to 24.73 ns (desktop) and 17.53 to 24.41 ns (mobile). The
  wall times spread wider, up to 28.89 ns on desktop, because the machine was shared.
  The loop uses 426 keys (glyphs 2 to 427 at 16 px, subpixel 0), all hits, and includes
  the index and the sink.
- 10,000 hits in one frame, median of 5 runs: 0.2229 ms desktop and 0.2240 ms mobile on
  CPU time (wall 0.2254 ms and 0.2292 ms). Target 0.25 ms, met on both presets. The
  slowest run was 0.2454 ms desktop and 0.2476 ms mobile (CPU time).
- Miss, every glyph at 12, 14, 16, 24 and 32 px with four buckets (8,560 keys), median of
  5 runs per miss: rasterize 47,953 ns, allocate and write 282 ns, the whole cache call
  48,574 ns. Each figure is its own median, so they do not add up exactly. In four of
  the five runs the rasterize median is within 6 percent of the cache-call median. In
  run 5 it is higher (78,055 ns against 58,260 ns), which is why the component medians
  are only indicative. The rasterize figure is higher than in an earlier series that
  ran under different load, so compare miss costs within one series only.
- Memory per cache: table 2 MiB (desktop) or 512 KiB (mobile), plus the pages that
  are touched, 4 MiB or 1 MiB each. The whole bench process (all scenarios and the font
  loaded) had a VmHWM median of 28.79 MiB over 5 runs (range 28.70 to 28.98 MiB) and a
  VmRSS median of 17.13 MiB at the end of the run. These are process numbers, not the
  cache alone.
- Churn, 1,000 frames, 1,712 keys per frame, with the 112, 120 and 128 px sets
  rotating every frame: 327,006 of 1,712,000 lookups failed with
  `text.glyph-cache-full` and no page was evicted. With blocks of 100 frames per set
  the failures were 294,600 and there were no evictions. The cause is in the next
  section.

## Known limit: whole-page eviction under a rotating working set

A page is protected when any hit or write touches it in the current frame. The
first-fit allocator places a new rectangle on whichever page has room, so the
misses of one frame are spread over every page that has room. Those pages are
then protected, and they hold stale glyphs that cannot be reclaimed. The failure
was confirmed by dumping the page stamps at the first failure: all four pages were
stamped with the current frame, and the cache returned `text.glyph-cache-full`
with no eviction.

Placing new rectangles on the newest page first, a scratch experiment outside this
commit, produced 4 evictions and reduced the failures to 250,524 of the rotating
set and 170,400 of the block set. It did not remove the failures, because any live
glyph on a page protects the whole page. The fix is per-rectangle free or
generational pages, and that is an open decision (Not decided below).

A steady UI at one size, or a working set that fits, does not hit this. The
112 and 128 px pair, and the 120 and 128 px pair, ran with zero failures and zero
evictions.

## Tests

- `text-glyph-cache` (in the 57 cases of the `text` binary): creation validation,
  lookup, rasterize once, face key, the four buckets as four entries with four
  bitmaps, 12 and 12.5 px as different entries, a space as a zero-size entry, the
  uploaded bytes equal the rasterized bitmap, rasterize errors store nothing, a
  too-large glyph, least recently used eviction with `pageEvictions()`, a current-frame
  page is never evicted, a full atlas with one page, the table load limit, a table of
  spaces returns `text.glyph-cache-full`, a lookup never returns an entry that differs
  only by subpixel, and entries that stay in a crowded table are found after a
  page's entries are removed.

## Sources

- FreeType reference: `FT_Outline_Translate` and `FT_LOAD_NO_BITMAP`. Not fetched
  in this session; the calls match the FreeType 2.15 headers in the Conan package.
- Mozilla, WebRender atlas allocation (see `render/atlas.md`). The bucketed
  allocator is the same idea. The glyph cache design is not taken from it.
- Knuth, The Art of Computer Programming vol. 3, section 6.4, Algorithm R (linear
  probing deletion). Cited from memory; not fetched in this session.
- Search results on Skia's strike cache and GPUI's atlas were read. They are
  third-party and were not verified against source, so they are not relied on.

## Not decided

- Colour emoji pages. A glyph cache for colour glyphs needs an RGBA page or a
  second cache. Not designed.
- SDF text. Not designed.
- Per-rectangle free, or generational pages, to fix the known limit above. The
  choice changes the atlas API, so it is left to the auditor.
