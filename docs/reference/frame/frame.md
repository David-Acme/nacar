# nacar::frame

Module `frame`: private headers in `src/frame/` (`display-list-builder.hxx`, `repaint-rects.hxx`, `frame-paint.hxx`)
and the sources `display-list-builder.cc`, `repaint-rects.cc` and `frame-paint.cc`. It is layer L5 and depends on
`scene`, `render`, `base-error` and `layout`. There is no header under `include/nacar/`. Tests:
`tests/unit/frame-*.cc`, goldens in `tests/data/frame/`.

## Display list

`DisplayListBuilder::build(scene, viewport)` walks the scene once in pre-order, the same order as
`Scene::forEachInPaintOrder`, and writes a `render::DisplayList`. The walk is iterative and keeps its ancestor
contexts in a vector.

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

## Partial repaint

`repaintRects` turns the scene damage into at most `MAX_REPAINT_RECTS` pixel rects. Each damage frame is rounded
outward to whole pixels and clamped to the surface. A non-finite frame means the whole surface. Empty results are
dropped. If more than `MAX_REPAINT_RECTS` rects remain, they collapse to one union rect.

`paintRegions` validates the target, the damage and the list, clears each region to zero bytes, and then calls
`render::paint` with those regions. The clear comes first so that a partial repaint leaves the same bytes as a full
repaint. `paintFull` is `paintRegions` over the whole target.

The renderer is built with `-ffp-contract=off`, and the frame module too, so the float math of a rect does not change
with the FMA setting of the compiler.

## Tests

- `frame-display-list-test.cc`: paint order, culling, viewport clip, opacity inheritance, opacity 0 and invisible
  subtrees, skipped kinds, counter reset.
- `frame-repaint-test.cc`: empty input, outward rounding, clamping and dropping, NaN, exactly `MAX_REPAINT_RECTS`
  kept, one more collapses to a union, capacity kept.
- `frame-paint-test.cc`: region cleared before paint, bytes outside it unchanged, whole region equal to `paintFull`,
  clipping at the target edge, and errors that leave the buffer unchanged.
- `frame-golden-test.cc`: six scenarios (colour, move, resize, removal, clip, reorder). Each one checks partial equal
  to full, and full equal to a stored golden. Two hand-checked pixels act as an independent oracle.
- `frame-property-test.cc`: 1000 seeded cases of random scenes with random mutations, checking partial equal to full
  after every step. `NACAR_PROPERTY_SEED` and `NACAR_PROPERTY_CASES` replay a run.

## Not built yet

- Text and image painting. Both are skipped and counted.
- Gradients. A fill is a solid colour.
- Partial repaint across a surface size change. A changed viewport needs a full repaint, because the partial path
  assumes a fixed-size surface.
- The steady-state allocation test and the release benchmark (`nacar-bench-frame`).
- The coverage figure for `src/frame/`.

## Not decided

- `MAX_REPAINT_RECTS` is 4. It was chosen by reasoning, not by measurement: each rect costs one pass over the list in
  `render::paint`. Measurement is open.
- Opacity cost. The scene damages a whole subtree when an opacity changes, so a fade of a large container marks every
  descendant each frame, and its damage rects collapse to the bounding box at the cap. Later options, not built: cache
  the subtree bounds, or render an opacity group as a layer.
- `DEPENDS` lists `layout` and `base-error` beyond the brief's `scene`, `render` and `base-memory`. Both are direct
  include needs of the module. This is a judgment call.
- The builder needs `Scene::update` to have run first. Nothing enforces that order yet.
