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
volatile-sink control case in the same binary shows that the counter sees an allocation.

Benchmark (`nacar-bench-frame`, clang release, 10,000 absolutely placed nodes, canvas 1920 x 1080 = 8,294,400 bytes,
101 frames per scenario). Each cell is the median of the frames in one run, shown as the range over three runs. The
machine was shared, with a load average of 14 to 22 during these runs, so run-to-run spread is large.

| Stage | Full frame | One-node colour change | One-node resize (layout) |
| --- | --- | --- | --- |
| (a) scene update and layout | 0.39 to 0.60 ms | 0.26 to 0.48 us | 4.6 to 8.2 ms |
| (b) display-list build | 1.78 to 2.21 ms | 1.01 to 1.48 ms | 0.90 to 2.12 ms |
| (c) damage computation | 0.4 to 0.6 us | 0.10 to 0.21 us | 0.5 to 0.7 us |
| (a)+(b)+(c) median of per-frame sums | 2.19 to 2.81 ms | 1.01 to 1.48 ms | 5.55 to 10.36 ms |
| (d) CPU raster, `render::paint` | 25.0 to 35.0 ms | 0.94 to 1.12 ms | 0.94 to 1.66 ms |
| (e) total, median of per-frame sums | 27.5 to 37.6 ms | 2.15 to 2.43 ms | 6.49 to 11.94 ms |
| Display list bytes | 1,240,000 | 1,240,000 | 1,240,000 |

Each stage is timed on its own within the same frame. The total is the per-frame sum of the four stages, so its median
is not the sum of the stage medians. The budget row is (a)+(b)+(c), the part to fit in the 1 ms UI-thread budget for a
one-node change.

For the one-node colour change, (a)+(b)+(c) is 1.01 to 1.48 ms, so it misses the 1 ms budget in all three runs. The
dominant stage is (b). The builder walks all 10,000 nodes and rewrites the full list of about 1.24 MB on every frame,
which is roughly 100 to 150 ns per node. That attribution is inferred from the per-node cost, not from a profile. For
the one-node resize, (a) dominates at 4.6 to 8.2 ms, and that is the layout pass over the flat tree. Nothing has been
optimised. The CPU raster is the test and fallback path, so it is reported but is not the budget question.

The earlier totals (39.5 ms full frame, 3.9 ms one-node change) came from a different timer under a load average of
about 50. They are superseded by this table. The figures are information only and are not a gate.

Coverage (`coverage` preset, the three frame test binaries): lines 98.38% (243 of 247; 4 missed), branches 93.15%
(68 of 73; 5 missed), functions 100%. The missed lines and branches are:

- `display-list-builder.cc` lines 80-81 and 109-110 return an error from `Scene::info`, and their branches are the
  `!info` and `!parent` tests. The builder only walks handles that the scene produced, so these are defensive and not
  reachable through the public API.
- `repaint-rects.cc` `isFinite`: the conjunction is never decided by `y`, `width` or `height` alone. The NaN test
  decides it at `x`, so the other short-circuit branches are not taken.

`frame-paint.cc` is fully covered: the early return for a region wholly outside the target is taken by the left,
right and above cases of `frame-paint-test.cc`.

## Not built yet

- Text and image painting. Both are skipped and counted.
- Gradients. A fill is a solid colour.
- Partial repaint across a surface size change. A changed viewport needs a full repaint, because the partial path
  assumes a fixed-size surface.
- A frame budget. The one-node colour change misses the 1 ms budget for (a)+(b)+(c), at 1.01 to 1.48 ms median, and the
  builder (b) is the dominant stage there. No optimisation has been made; the fix is for the owner to plan (see Measured).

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
