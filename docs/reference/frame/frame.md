# nacar::frame

Module `frame`: private headers in `src/frame/` (`display-list-builder.hxx`, `repaint-rects.hxx`, `frame-paint.hxx`)
and the sources `display-list-builder.cc`, `repaint-rects.cc` and `frame-paint.cc`. It is layer L5 and depends on
`scene`, `render`, `base-error` and `layout`. There is no header under `include/nacar/`. Tests:
`tests/unit/frame-*.cc`, goldens in `tests/data/frame/`.

## Display list

`DisplayListBuilder::build(scene, viewport)` writes a `render::DisplayList` in the order of
`Scene::forEachInPaintOrder`. A cold build walks the scene once in pre-order. The walk is iterative and keeps its
ancestor contexts in a vector. A warm build reuses the previous list and reruns only what changed, as described in
Incremental build below. Both paths produce the same bytes for the same scene.

- The root context has opacity 1 and clip equal to the viewport.
- A node's effective opacity is its inherited opacity times its own. A node with `visible` false, or with effective
  opacity 0, is skipped together with its subtree.
- A node whose children are clipped (`clipsChildren`) passes its bounds, intersected with the inherited clip, to its
  children. Other nodes pass their clip through unchanged.
- A visible node whose bounds do not meet its clip is culled. It is counted, not emitted.
- `rect` nodes, and any node with a fill, a border or corners, emit a rect record. The rect uses the node's absolute
  bounds, its corner radii, and a fill alpha scaled by the effective opacity with rounding to the nearest value. A
  group with none of those emits nothing.
- `text` and `image` nodes emit nothing and are counted as skipped.
- `BuildCounters` report visited, emitted, culled and skipped nodes. A rebuild resets them.

The builder reads the scene after `Scene::update` has run. It owns its list and clears it without releasing capacity,
so a steady state reuses memory.

## Incremental build

`build` keeps the list of the previous call. The scene keeps a journal of the nodes whose display inputs changed,
read with `Scene::takeDisplayChanges`: a paint change, a bounds change, and a visibility, clip or opacity change mark
the node. A change to a clipping parent's bounds, or to an opacity, marks its subtree. Attach, detach and move set a
shape flag.

- Cold path: the first build, a different scene, a changed viewport, or a journal that this builder does not own
  (another consumer took it, which the scene reports as `resync`) runs the full walk.
- The warm path is taken only when the journal covers at most half of the live nodes. Above that, judging each
  journaled node costs more than the full walk (measured: with every node changed, the warm path was about 2.2 times
  slower than the full walk), so the full walk runs. Both paths give the same bytes.
- Warm path, same shape: each journaled node is judged again and its record is overwritten in place. Its ancestors
  are read through the scene, so an inherited hidden or zero-opacity ancestor is seen. The cost is proportional to the
  journal and each node's depth, not to the scene size.
- Warm path, changed shape (a rect appeared or disappeared, a node was moved or removed, or a node went from emitted to
  culled): one merge pass copies the clean records of the previous list and recomputes the journaled ones, in paint
  order, then swaps the lists.
- `BuildCounters` are whole-scene totals, the same totals a full walk reports. Each slot keeps its last outcome, and a
  warm build changes the totals only for the slots it judged again.

Sources. Gecko's retained display lists keep the previous list and rebuild only the changed parts, falling back to a
full build when that is cheaper: https://hacks.mozilla.org/2018/06/retained-display-lists/ and background at
https://mozillagfx.wordpress.com/2018/01/09/retained-display-lists/. Chromium's `PaintController` caches display items
per client and validates them per paint: https://chromium.googlesource.com/chromium/src/+/HEAD/third_party/blink/renderer/platform/graphics/paint/paint_controller.h.
Flutter's repaint boundaries re-record only dirty layers; the trade-offs are discussed in flutter/flutter issues 21756,
32662 and 101941 (secondary sources). Zed's GPUI replays clean views from the previous frame; PR 65951 shows that the
validity of a cached view must include its inherited opacity and clip, and issue 4350 and PR 66451 discuss the
invalidation (secondary sources).

Chosen: a Gecko-style retained list with a per-node journal from the scene. Overwriting in place keeps a same-shape
change at O(journal). A single merge pass handles a shape change. The full walk remains the cold path, so the output is
the same walk in both cases.

Rejected:

- Chromium-style copy of every item each paint. The output is rewritten at O(scene) per frame, which is the cost this
  change removes.
- Flutter-style layers. They need a layered display format and a compositor change. The flat `render::DisplayList`
  and the single raster pass stay as they are, so this is out of scope.
- GPUI-style replay of cached views. The scene has no view boundaries to cache, so there is nothing to replay.

## Partial repaint

Scene damage is produced for every change of a node's bounds, clip or visibility, not only when its clipped area
changes. A child whose bounds move while its clip hides the difference still changes its edge pixels, for example
the corner arc of a rounded rect. The test `a rounded child that moves inside a fully covered clip damages the clip`
in `scene-update-test.cc` covers this, and the property test found it.

`repaintRects` turns the scene damage into at most `MAX_REPAINT_RECTS` pixel rects. Each damage frame is rounded
outward to whole pixels and clamped to the surface. A non-finite frame means the whole surface. Empty results are
dropped. If more than `MAX_REPAINT_RECTS` rects remain, they collapse to one union rect.

`paintRegions` validates the target, the damage and the list, clears each region to zero bytes, and then calls
`render::paint` with those regions. The clear comes first so that a partial repaint leaves the same bytes as a full
repaint. `paintFull` is `paintRegions` over the whole target.

The renderer is built with `-ffp-contract=off`, and the frame module too, so the float math of a rect does not change
with the FMA setting of the compiler.

## Tests

- `frame-display-list-test.cc`: paint order, culling, viewport clip, nested clips, opacity inheritance, opacity 0 and
  invisible subtrees, skipped kinds, counter reset.
- `tests/alloc/frame-alloc-test.cc`: steady-state frames allocate nothing, with a volatile-sink control.
- `frame-repaint-test.cc`: empty input, outward rounding, clamping and dropping, NaN, exactly `MAX_REPAINT_RECTS`
  kept, one more collapses to a union, capacity kept.
- `frame-paint-test.cc`: region cleared before paint, bytes outside it unchanged, whole region equal to `paintFull`,
  clipping at the target edge, a region wholly outside the target (left, right and above) that changes no byte, and
  errors that leave the buffer unchanged.
- `frame-golden-test.cc`: six scenarios (colour, move, resize, removal, clip, reorder). Each one checks partial equal
  to full, and full equal to a stored golden. Two hand-checked pixels act as an independent oracle.
- `frame-property-test.cc`: 1000 seeded cases of random scenes with random mutations, checking partial equal to full
  after every step. `NACAR_PROPERTY_SEED` and `NACAR_PROPERTY_CASES` replay a run. Each check compares, against a cold
  build of a twin scene that received the same operations, the display list bytes and the counters, and then the
  partial paint of the damage against a full paint. The mutations include viewport switches and builds by a second
  builder on the same scene.
- `frame-incremental-test.cc`: a colour change, adding and reparenting and removing nodes, a viewport change, a second
  builder on the same scene, a builder reused on another scene, and a journal that changes every node. Each one checks
  the incremental result against a cold build of the twin scene.
- `display-list-bytes.hxx` (in `tests/support`): the byte serialisation of a display list and of the counters that
  the tests compare.

## Measured

Allocation: after a warm-up, 300 colour frames on a 2000-node scene allocate nothing (`nacar-test-frame-alloc`). A
volatile-sink control case in the same binary shows that the counter sees an allocation. The incremental path passes
the same test.

Profile before the change. `perf` is not installed and this machine gives no root, so `perf` could not be used. A `-pg`
build with gprof attributed the time to the bench as a whole: `paintRegions` 26%, coverage 23%, compositing 10%,
`Scene::info` 7.9%, Yoga layout getters at least 6%. gprof has no entry for the builder, so it did not isolate stage (b). A scratch timing
program measured stage (b) on the old builder: p50 3.3 to 3.5 ms, and `Scene::info` on the 10,000 nodes alone took p50
2.8 to 3.0 ms. So about 85 to 90% of the old stage (b) was one `info` call per node, which is why the warm path judges
only the journaled nodes.

Benchmark (`nacar-bench-frame`, g++ Release build in `build/release`, 10,000 absolutely placed nodes, canvas 1920 x 1080 = 8,294,400
bytes, 101 frames per scenario). Each stage is timed within the same frame, and p50 and p95 are over the frames of one
run. The baseline binary was built from `a34204f` and run interleaved with the new one, three runs each. Its compiler and flags were not recorded in this session, so the comparison assumes the same toolchain. The machine was
shared. During the final series the one-minute load was 24 to 26 and the five-minute load 32 to 34. The baseline binary
printed a median for each stage and p95 only for the budget and total, so per-stage p95 has no baseline figure.

Values are per run, in the order run 1, run 2, run 3.

| Scenario, stage | Baseline (median) | Incremental p50 | Incremental p95 |
| --- | --- | --- | --- |
| One-node colour, (b) build | 3.41 / 3.55 / 3.51 ms | 5.21 / 4.69 / 4.42 us | 8.18 / 6.38 / 6.02 us |
| One-node colour, (a)+(b)+(c) budget | 3.41 / 3.55 / 3.51 ms (p95 8.10 / 4.33 / 3.83 ms) | 7.07 / 6.42 / 5.99 us | 10.71 / 8.58 / 8.19 us |
| 100 changed nodes, (b) build | not measured, see below | 121.3 / 122.3 / 121.0 us | 161.1 / 146.0 / 164.4 us |
| 100 changed nodes, (a)+(b)+(c) budget | not measured, see below | 135.9 / 137.3 / 136.6 us | 175.3 / 173.8 / 184.8 us |
| All 10,000 nodes changed, (b) build | 3.58 / 3.56 / 3.64 ms | 4.40 / 4.48 / 4.22 ms | 7.85 / 9.74 / 10.76 ms |
| All 10,000 nodes changed, (a)+(b)+(c) budget | 4.33 / 4.28 / 4.37 ms (p95 10.50 / 7.81 / 7.75 ms) | 5.11 / 5.19 / 4.93 ms | 8.50 / 12.72 / 11.59 ms |
| One-node resize, (b) build | 3.46 / 3.50 / 3.61 ms | 5.71 / 6.00 / 6.05 us | 7.44 / 7.49 / 8.38 us |
| One-node resize, (a)+(b)+(c) budget | 13.07 / 13.86 / 14.08 ms (p95 22.73 / 18.95 / 30.01 ms) | 10.79 / 9.94 / 10.43 ms | 22.44 / 19.06 / 18.24 ms |

For the one-node resize, the (a)+(b)+(c) median of 9.9 to 10.8 ms is almost all stage (a), the layout pass, because (b) is about 6 us. That is outside this change
and is reported only. Stage (d), the CPU raster, is not part of the budget and is about 1.8 to 1.9 ms for the colour scenario
and 50 to 55 ms for the full frame in both builds; it is not compared here.

What the numbers say:

- One changed node: the builder cost falls from about 3.4 ms to 4 to 5 us. The (a)+(b)+(c) budget of 6 to 7 us p50 is
  well inside the 1 ms budget, and p95 is 10.71 us at most.
- 100 changed nodes: the budget is 136 to 137 us p50 and 174 to 185 us p95, inside the 1 ms budget. The baseline has no
  100-node scenario, but it rebuilds every node on every frame, so its builder cost does not depend on the count. Its
  full-frame figure of 3.6 ms is the comparable number. This is an inference from the baseline code, not a measurement.
- All nodes changed: the warm path would cost about 2.2 times the full walk, so the builder takes the full walk instead
  when the journal covers more than half of the live nodes. What remains is about 20 to 25% over the old full walk
  (4.2 to 4.5 ms against 3.6 ms). That is the cost of journaling and slot bookkeeping on the cold path. It is not
  optimised. A full-change frame still misses the 1 ms budget, as it did before this change.

The first series, run before the journal-size fallback, showed the cost that the fallback removes. There the all-nodes
builder took 8.0 to 9.1 ms p50 under a one-minute load of 33 to 41. The baseline in that series gave 3.6 ms for the full
walk in runs 2 and 3, and 8.0 ms in run 1, which had the highest load (41). The baseline one-node colour build in that
series was 3.3 to 3.6 ms, in line with the table.

Coverage (`coverage` preset, `nacar-test-frame`, `nacar-test-frame-property` and `nacar-test-frame-alloc`, `llvm-cov
report` on the three files of `src/frame`): lines 97.25% (13 of 473 missed), branches 92.40% (13 of 171 missed),
functions 100%, regions 96.74% (7 of 215 missed). Per file, `display-list-builder.cc` is 96.36% of lines and 92.59% of
branches, `repaint-rects.cc` is 100% of lines and 86.36% of branches, and `frame-paint.cc` is 100% of lines and of
branches.

The 13 missed lines of `display-list-builder.cc` are of two kinds. Twelve are error returns that run when `Scene::info`
or a layout lookup fails: lines 119-120, 156-157, 181-182, 200-201, 204-205 and 290-291. The builder only asks for
handles that the scene produced, so the public API cannot reach them. Line 399 is the `absent` label of the tally
switch. It shares its body with `visited`, and a slot is only tallied after it has an outcome, so it is kept for an
exhaustive switch and never taken. In `repaint-rects.cc` the three missed branches are the non-finite cases of `y`,
`width` and `height` in `isFinite`: the NaN test on `x` decides the conjunction first, so those branches are never
evaluated false.

## Not built yet

- Text and image painting. Both are skipped and counted.
- Gradients. A fill is a solid colour.
- Partial repaint across a surface size change. A changed viewport needs a full repaint, because the partial path
  assumes a fixed-size surface.
- A frame budget for a full-change frame. When every node changes, the builder takes the full walk and still misses the
  1 ms budget, at 4.9 to 5.2 ms p50 for (a)+(b)+(c). The one-node colour change is inside the budget (see Measured). The
  one-node resize misses it because of the layout pass (a), which is out of scope.

## Not decided

- `MAX_REPAINT_RECTS` is 4. It was chosen by reasoning, not by measurement: each rect costs one pass over the list in
  `render::paint`. Measurement is open.
- Opacity cost. The scene damages a whole subtree when an opacity changes, so a fade of a large container marks every
  descendant each frame, and its damage rects collapse to the bounding box at the cap. Later options, not built: cache
  the subtree bounds, or render an opacity group as a layer.
- Opacity is applied per primitive. The builder multiplies each rect's fill and border alpha by the effective opacity,
  and does not composite a group as a layer. Overlapping children of a translucent group therefore show through each
  other, so the group does not fade as one image, which is not true group opacity. The later option is an offscreen
  layer per opacity group, rendered once and blended at the group's opacity. Not built.
- `DEPENDS` lists `layout` and `base-error` beyond the brief's `scene`, `render` and `base-memory`. Both are direct
  include needs of the module. This is a judgment call.
- The builder needs `Scene::update` to have run first. Nothing enforces that order yet.
