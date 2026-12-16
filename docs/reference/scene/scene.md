# nacar::scene

Module `scene`: private headers in `src/scene/` (`scene.hxx`, `geometry.hxx`, `component-table.hxx`, `damage.hxx`,
`scene-errors.hxx`) and the sources `scene.cc`, `scene-tree.cc`, `scene-update.cc`, `scene-query.cc` and `damage.cc`.
It is layer L4 and depends on `base-memory`, `base-error` and `layout` only. There is no header under `include/nacar/`:
the scene is internal until the runtime and the renderer use it. Tests: `tests/unit/scene-*.cc`,
`tests/alloc/scene-alloc-test.cc`; benchmark: `tests/bench/scene-bench.cc`.

## Model

A `Scene` owns its nodes in a `memory::SlotMap` and hands out `NodeHandle` values, each a `SlotHandle` (index and
generation). A handle whose node was removed is rejected by every call with `scene.invalid-node`, and it never reaches
another node, because a reused slot gets a new generation.

- Kinds are `group`, `rect`, `text` and `image`. Any kind may have children. `text` and `image` hold only an opaque
  `std::uint32_t` resource id; shaping and decoding belong to other layers.
- The root is a `group` created with the scene. It cannot be removed or moved.
- Each scene node owns one node in the scene's `nacar::LayoutTree`, and the layout child order always equals the scene
  child order. Style changes are forwarded with `setStyle`.
- Layout has no detach call. Moving an attached subtree therefore reads back the subtree's styles, removes the
  subtree from layout and rebuilds it under the new parent. A removal of a detached node inserts it under the root for
  a moment so that layout can free it.

## Hot and cold split

Each node has one hot record, read by layout, hit testing and paint. Cold data lives in component tables indexed by
slot and exists only for the nodes that set it.

| Part | Contents | Bytes |
| --- | --- | --- |
| Hot record `Scene::Node` | 6 `uint32` (parent, first and last child, previous and next sibling, child count), layout `NodeId`, absolute `bounds`, inherited `clip`, kind, six flags | 76 |
| `SlotMap` overhead per slot | generation, free link, `optional` tag | 12 |
| Hot total per node | checked by `static_assert` against `NODE_BYTE_BUDGET` (96) | **88** |
| Cold row: fill | `Color` plus two `uint32` indices | 12 |
| Cold row: border | `Border` plus two indices | 16 |
| Cold row: corners | `Corners` plus two indices | 24 |
| Cold row: opacity | `float` plus two indices | 12 |
| Cold row: resource | `uint32` plus two indices | 12 |
| Sparse index, per table and per slot | `rowOfSlot_` entry | 4 |
| Yoga node (layout, outside the budget) | `sizeof(facebook::yoga::Node)` | 584 |

The figures come from `Scene::footprint()`, which the unit test prints. The Yoga figure is the size of the Yoga node
object alone; the layout slot that holds it adds its own bytes and is not counted here. The 96 B budget counts only the
scene node, as the owner decided on 2026-12-15; layout has its own budget (ADR 0024).

## Operations and errors

Each mutating call checks its arguments before it changes anything. When several checks fail, the first in this order
is reported.

| Call | Errors, in check order |
| --- | --- |
| `createNode(kind)` | slot map full (memory error) |
| `appendChild(parent, child)` | `scene.invalid-node` (either handle); `scene.root-fixed` (child is the root); `scene.already-attached`; `scene.cycle` (child is the parent or one of its ancestors) |
| `insertBefore(sibling, child)` | `scene.invalid-node`; `scene.root-fixed`; `scene.no-parent` (sibling has no parent); `scene.already-attached`; `scene.cycle` |
| `reparent(child, parent)` | `scene.invalid-node`; `scene.root-fixed`; `scene.cycle` |
| `removeSubtree(node)` | `scene.invalid-node`; `scene.root-fixed` |
| `setStyle(node, style)` | `scene.invalid-node`, then the layout errors for the style |
| `setVisible`, `setHitTestable`, `setClipsChildren` | `scene.invalid-node` |
| `setFill`, `setBorder`, `setCorners`, `setOpacity` | `scene.invalid-node`, then `scene.invalid-value` (opacity must be finite and in [0, 1]; border width and corner radii must be finite and not negative) |
| `setResource(node, id)` | `scene.invalid-node`; `scene.wrong-kind` unless the node is `text` or `image` |
| `info(node)` | `scene.invalid-node` |
| `update(viewport)` | `scene.invalid-viewport` (width or height not finite or negative), then layout errors |

`reparent` appends the child at the end of the new parent's children, even when the parent is the current parent. A
reparent to a detached parent detaches the subtree from the root: its old area is damaged, and the subtree gets no
layout and no bounds until it is attached again.

## Update

`update(viewport)` returns `Result<std::span<const Frame>>`, the frame's damage. The span stays valid until the next
`update`.

1. Validate the viewport. Damage starts with the rectangles recorded by removals since the last update.
2. If the viewport differs from the last applied one, the root becomes layout-dirty.
3. If any attached node is layout-dirty, run one layout pass (`LayoutTree::compute`), then visit every node in
   pre-order. Each node takes its absolute bounds from its parent's bounds and its layout frame, its clip from the
   clipping ancestors, and its visibility from its parent and itself. A node whose old or new painted area differs,
   or which is paint-dirty, adds both areas to the damage. A node counts as changed when its bounds, clip or visibility
   differs from before, not only when its painted area differs.
4. Otherwise, if any node is paint-dirty, visit only those nodes. Each one recomputes its visibility and clip by
   climbing its ancestors, and adds its old and new painted area to the damage.
5. Clear the dirty flags and lists, and return the damage.

An update with nothing dirty runs no layout, visits no node and returns an empty span. The counters `layoutPasses` and
`nodesVisited` record that: the tests check them. A layout-dirty mark is set only for attached nodes, so edits inside a
detached subtree cost nothing at the next update. If `compute` fails, the dirty flags stay set and the next update
retries.

## Damage

- A node's painted area is its absolute bounds, clipped by the bounds of every clipping ancestor. It is empty when the
  node or one of its ancestors is invisible, or when the node is detached.
- A node that changes contributes its old and its new painted area. A removal contributes the area the node had at the
  last update.
- Rectangles that overlap are merged, repeatedly, until none overlap. The list holds at most `MAX_DAMAGE_RECTS` (8)
  rectangles; a ninth replaces the whole list by one bounding rectangle.
- A change that the clip hides still damages. A rounded child that moves while the clip covers its clipped area in both
  positions keeps that area, but its corner pixels change, so the old and new areas are damaged. The test
  `a rounded child that moves inside a fully covered clip damages the clip` covers it.
- Damage is not clipped to the viewport.

## Display journal

The frame builder reads which nodes changed through `takeDisplayChanges(consumer, changes)`. `DisplayChanges` holds the
handles whose display inputs changed since the previous take, a `shape` flag that is set by attach, detach and move, and
a `resync` flag. The scene marks a node when its paint, bounds, clip, visibility or opacity changes. A change to a
clipping ancestor's bounds, or to an opacity, marks the subtree. A take clears the journal and the per-node flags.

`resync` is set when the consumer is not the one that took the previous journal, so a second consumer or a different
builder never reads a partial journal as complete. A builder that sees `resync` rebuilds from the whole scene. `hasNode`
reports whether a handle still names a live node, so a removed handle in the journal is recognised.

## Hit testing

`hitTest(point)` returns the topmost node under the point, or nothing.

- Paint order is pre-order: a parent is below its children, and a later sibling is above an earlier one. The last hit in
  that order wins.
- A node is hit when it is hit-testable, the point lies in its painted area, and it and all its ancestors are visible.
  An invisible node hides its whole subtree. A clipping ancestor hides the parts of its children outside its bounds.
- `setHitTestable(false)` removes only that node; its children can still be hit.
- Opacity does not affect hit testing.
- Hit testing uses the bounds and clips stored by the last `update`. Visibility and hit-testable flags are read live. A
  node attached after the last update has no bounds yet, so it is not hit until the next update. A removed node is not
  hit at once.
- The search is a linear scan over the tree, pruned at invisible and clipped subtrees. There is no spatial index yet.

## Paint traversal

`forEachInPaintOrder(visit)` calls `visit(handle, kind, bounds, clip)` for every visible node, in the same pre-order as
hit testing. `bounds` is the absolute frame as of the last update, and `clip` is the intersection of the clipping
ancestors' bounds, or nothing when no ancestor clips. Subtrees below invisible nodes are skipped. The traversal does not
allocate.

## Threading

Scene objects are used from the UI thread only and have no internal synchronization. The module has no threads, so
there is no tsan preset for it.

## Allocation

After a warm-up, paint changes, `update` calls that run no layout pass, `hitTest` and `forEachInPaintOrder` allocate
nothing (`scene-alloc`, 2000 nodes, 300 rounds). A layout pass allocates 481 times over 300 passes on the test tree,
1.6 per pass, counting a `setStyle` and an `update` per pass. All of them are Yoga's: one flex-line item list per flex
line of each container with children (`calculateFlexLine`). The scene adds none; `layout-alloc` measures the same 481
on the bare `LayoutTree`. The scene test asserts that exact count. The zero-allocation layout pass is not met; see
[layout.md](../layout.md), Allocation and Not decided.

## Benchmark

`nacar-bench-scene` times 10,000 nodes in a fan-out tree. Each figure is the median of five runs of the benchmark,
in release, on this machine. Timings follow the load on the host: the same binary gave layout passes from 1.1 to 4.9 ms
over two batches of five runs, so compare figures only within one batch. `layout-pass-ns` is one `setStyle` and one
`update`, averaged over 300 passes in each run. The pass walks every node of the tree, so its time includes the scene
walk, not only Yoga; the split is not measured.

| Measure | Median of 5 |
| --- | --- |
| Colour update of one node (`colour-update-ns`) | 1593 ns |
| Move a subtree under another parent, including its layout pass (`move-subtree-update-ns`) | 69.7 ms |
| 10,000 hit tests, linear scan (`hit-tests-10k-ns`) | 4.33 s |
| One layout pass, `setStyle` and `update` (`layout-pass-ns`) | 4.28 ms |
| Hot bytes per node (`hot-bytes-per-node`) | 88 B |
| Cold fill row (`cold-fill-row-bytes`) | 12 B |
| Cold sparse index per slot (`cold-sparse-index-bytes-per-slot`) | 4 B |
| Yoga node, `sizeof(facebook::yoga::Node)` (`yoga-node-bytes`) | 584 B |

## Not decided

- Handles carry no scene identity. A handle from another scene with the same index and generation is accepted.
- Reparent always appends; there is no reparent-before.
- Opacity is stored per node. The frame module multiplies it down the tree, so a change to it damages the whole subtree. The cost is O(subtree size) marking per call. A fade of a large container marks every descendant each frame, and its damage rects collapse to the bounding box once they reach the cap of 8.
- Hit testing has no spatial index.
- Damage is not clipped to the viewport.
- The zero-allocation layout pass: Yoga's flex-line item list blocks it. See [layout.md](../layout.md), Not decided.
