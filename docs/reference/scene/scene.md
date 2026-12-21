# nacar::scene

Module `scene`: private headers in `src/scene/` (`scene.hxx`, `geometry.hxx`, `component-table.hxx`, `damage.hxx`,
`scene-errors.hxx`) and the sources `scene.cc`, `scene-tree.cc`, `scene-update.cc`, `scene-query.cc`, `scene-bounds.cc`
and `damage.cc`.
It is layer L4 and depends on `base-memory`, `base-error` and `layout` only. There is no header under `include/nacar/`:
the scene is internal until the runtime and the renderer use it. Tests: `tests/unit/scene-*.cc`,
`tests/unit/scene-hit-property-test.cc`, `tests/alloc/scene-alloc-test.cc`; benchmark: `tests/bench/scene-bench.cc`.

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
| Hot record `Scene::Node` | 6 `uint32` (parent, first and last child, previous and next sibling, child count), layout `NodeId`, absolute `bounds`, inherited `clip` as a `Frame` with a presence bit, subtree bounds `subtree` (`Edges`, 16 B), kind, eight 1-bit flags | 84 |
| `SlotMap` overhead per slot | generation, free link, `optional` tag | 12 |
| Hot total per node | checked by `static_assert` against `NODE_BYTE_BUDGET` (96) | **96** |
| Cold row: fill | `Color` plus two `uint32` indices | 12 |
| Cold row: border | `Border` plus two indices | 16 |
| Cold row: corners | `Corners` plus two indices | 24 |
| Cold row: opacity | `float` plus two indices | 12 |
| Cold row: resource | `uint32` plus two indices | 12 |
| Sparse index, per table and per slot | `rowOfSlot_` entry | 4 |
| Yoga node (layout, outside the budget) | `sizeof(facebook::yoga::Node)` | 584 upstream, 608 with the local patch |

The hot total is exactly the budget, so the node has no spare bytes. The subtree bounds fit because the clip is stored as
a `Frame` plus a bit instead of an `optional<Frame>`, and the flags are single bits.

The figures come from `Scene::footprint()`, which the unit test prints. The Yoga figure is the size of the Yoga node
object alone; the layout slot that holds it adds its own bytes and is not counted here. The local patch adds one
`std::vector` of item pointers (24 B) to each node, and a container's list holds pointers up to the capacity of its
children (8 B per slot), so a container with children keeps one list of that size. The 96 B budget counts only the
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

Subtree bounds stay exact for the attached tree. Structural calls refresh them along the ancestors they change:
`appendChild`, `insertBefore` and `reparent` union the attached subtree into the new ancestors and stop at the first
ancestor that does not change; `removeSubtree`, a move away from the old parent and `setClipsChildren` recompute the
chain above the change and stop when it is unchanged. An attach or a move recomputes the moved subtree, so it costs the
size of that subtree. In `update`, a node whose bounds or clip changed is marked together with its ancestors, and one
post-order pass recomputes only the marked nodes. A one-node colour change marks nothing. Visibility and hit-testable
flags are not in the subtree bounds, so changing them costs nothing.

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
- The search runs in reverse paint order: the children of a node from last to first, each before the node itself. Each
  node keeps `subtree`, the bounds of everything it can paint or hit: its own bounds clipped by its clip, united with its
  children's subtree bounds clipped by its child clip. A subtree whose `subtree` bounds miss the point is skipped, and so
  is an invisible node. The first hit in that order is the topmost one. There is no global spatial index.
- The cost follows the depth and the number of siblings that the search visits on the path to the point. It does not
  follow the node count. A parent with many children is still checked child by child; see Not decided.
- `tests/unit/scene-hit-property-test.cc` checks this search against the old linear scan, kept in the test as the
  reference, after every mutation of random trees, at random points and at edge and corner points.

## Paint traversal

`forEachInPaintOrder(visit)` calls `visit(handle, kind, bounds, clip)` for every visible node, in the same pre-order as
hit testing. `bounds` is the absolute frame as of the last update, and `clip` is the intersection of the clipping
ancestors' bounds, or nothing when no ancestor clips. Subtrees below invisible nodes are skipped. The traversal does not
allocate.

## Threading

Scene objects are used from the UI thread only and have no internal synchronization. The module has no threads, so
there is no tsan preset for it.

## Allocation

After the first update, paint changes, `update` calls that run no layout pass, `hitTest` and `forEachInPaintOrder` allocate
nothing (`scene-alloc`, 2000 nodes, 300 rounds). A layout pass allocates nothing either, on the 2000-node flat tree or on
the six-level tree of 976 nodes, over 300 passes, counting a `setStyle` and an `update` per pass. The first update after
the tree is built allocates nothing, and neither does a worst-case update that moves 40 scattered nodes.

Yoga supplies the layout part through the local patch `yoga/3.2.0-nacar.1`, which keeps each container's flex-line item
list in its node. Before the patch the same trees allocated, in a Debug build, 481 times over 300 passes on the flat
tree and 17773 times on the nested tree. See [layout.md](../layout.md), Allocation and Decision.

`Scene::create` reserves `pending_` and `damage_` to `DAMAGE_LIST_CAPACITY`, which is `MAX_DAMAGE_RECTS + 1`. `addDamage`
collapses the list to one bounding box only when it holds more than `MAX_DAMAGE_RECTS`, so neither list grows past the
reserved count. Unit tests pin the cap of `MAX_DAMAGE_RECTS` under many moved nodes.

## Benchmark

### Layout pass with the local Yoga patch

`nacar-bench-scene` times 10,000 nodes in a fan-out tree, and a six-level tree of 976 nodes for the nested layout pass.
Each figure is the median of five runs in release, with the stock and the patched Yoga interleaved, on a shared 16-core
host. The load average during the runs was 20 to 31. The range of each figure across the five runs is in brackets. The
ranges overlap for every timing, so the table does not show a timing change from the patch. The allocation counts above
are the measured effect. `layout-pass-ns` is one `setStyle` and one `update`, averaged over 300 passes in each run; it
walks every node, so its time includes the scene walk.

| Measure | Stock Yoga 3.2.0 | Local patch `yoga/3.2.0-nacar.1` |
| --- | --- | --- |
| Colour update of one node (`colour-update-ns`) | 1753 ns [1413 to 2024] | 1754 ns [1613 to 2044] |
| Move a subtree under another parent, with its layout pass (`move-subtree-update-ns`) | 52.9 ms [52.5 to 54.7] | 53.2 ms [52.3 to 54.4] |
| 10,000 hit tests, linear scan (`hit-tests-10k-ns`) | 2.34 s [2.27 to 2.40] | 2.39 s [2.30 to 2.49] |
| One layout pass, flat tree (`layout-pass-ns`) | 2.17 ms [2.05 to 2.61] | 2.21 ms [2.05 to 2.32] |
| One layout pass, nested tree (`nested-layout-pass-ns`) | 136 us [132 to 142] | 135 us [134 to 137] |
| Hot bytes per node (`hot-bytes-per-node`) | 88 B | 88 B |
| Cold fill row (`cold-fill-row-bytes`) | 12 B | 12 B |
| Cold sparse index per slot (`cold-sparse-index-bytes-per-slot`) | 4 B | 4 B |
| Yoga node, `sizeof(facebook::yoga::Node)` (`yoga-node-bytes`) | 584 B | 608 B |

Peak resident memory of the bench process, which builds the 10,000-node scene, was 14.2 to 14.4 MiB on stock Yoga and
14.7 MiB on the patch (two runs each, `ru_maxrss`). The patch adds about 0.4 MiB, roughly 45 bytes per node: the 24 B
list object and the pointer storage of each container's list. This is the whole process, not the scene alone, so it is
not the scene budget.

### Hit testing by subtree bounds

`nacar-bench-scene` builds the 10,000-node fan-out tree and the nested tree. Each measure is the median of five repeats
within one run.
`colour-update-ns` is the mean of 500 updates of one node's fill, each followed by an `update`. `layout-pass-ns` is one
`setStyle` and one `update`, averaged over 300 passes. Each pass walks every node, so its time includes the scene walk,
not only Yoga; the split is not measured. The per-query figures time each of 10,000 hit tests on its own, on four trees:
`fan-out` is the tree of the other measures; `deep` is ten chains of 1,000 nodes, each node covering the point; `overlap`
is 10,000 siblings that all cover the point and are all hit-testable, so the topmost one is found first; and
`overlap-skipped` has the same siblings with only the first (bottom) one hit-testable, so each query visits all of them.

The table gives the median of three interleaved runs, before and after, with the range of the three in brackets. The
'before' binary is the scene sources of commit 1045089 built with the same bench. The host was shared: its load average
was 30 to 48 on 16 cores during the runs, so compare figures only within one batch.

| Measure | Before | After |
| --- | --- | --- |
| Colour update of one node (`colour-update-ns`) | 140 ns (136 to 144) | 147 ns (141 to 158) |
| Move a subtree under another parent, including its layout pass (`move-subtree-update-ns`) | 190 ms (162 to 246) | 121 ms (120 to 170) |
| One layout pass, `setStyle` and `update` (`layout-pass-ns`) | 8.89 ms (7.50 to 12.17) | 8.41 ms (4.57 to 8.82) |
| 10,000 hit tests on `fan-out`, total (`hit-tests-10k-ns`) | 5.21 s (4.75 to 5.47) | 0.63 s (0.45 to 0.88) |
| Hot bytes per node (`hot-bytes-per-node`) | 88 B | 96 B |
| Peak resident memory (`peak-rss`), all scenes in one process | 37.0 MB | 37.3 MB |

Per query, p50 and p95 of 10,000 individually timed hit tests. `nacar-bench-hit` times these four trees, one at a time,
and also reports `clock-read-ns`, the median cost of one clock read, a floor under every per-query figure:

| Tree | p50 before | p50 after | p95 before | p95 after |
| --- | --- | --- | --- | --- |
| `fan-out` (`hit-fan-out`) | 161 µs (161 to 162) | 27 µs (27 to 28) | 427 µs (350 to 2,666) | 40 µs (36 to 40) |
| `deep` (`hit-deep`) | 238 µs (235 to 238) | 16 µs (16 to 16) | 3,429 µs (1,765 to 4,400) | 17 µs (16 to 17) |
| `overlap` (`hit-overlap`) | 177 µs (175 to 178) | 0.08 µs (0.08 to 0.08) | 2,272 µs (227 to 3,340) | 0.09 µs (0.09 to 0.09) |
| `overlap-skipped` (`hit-overlap-skipped`) | 135 µs (134 to 138) | 151 µs (149 to 152) | 179 µs (165 to 1,203) | 219 µs (205 to 296) |

On `overlap-skipped` the search visits every candidate, so the cost per candidate is about 10 percent above the linear
scan's per-node cost, a gap that the load moves between batches. The cold rows and the Yoga node are unchanged: 12 B fill row,
4 B sparse index per slot, 584 B Yoga node (these runs used stock Yoga 3.2.0, before the local patch).

## Not decided

- Handles carry no scene identity. A handle from another scene with the same index and generation is accepted.
- Reparent always appends; there is no reparent-before.
- Opacity is stored per node. The frame module multiplies it down the tree, so a change to it damages the whole subtree. The cost is O(subtree size) marking per call. A fade of a large container marks every descendant each frame, and its damage rects collapse to the bounding box once they reach the cap of 8.
- Hit testing checks every child of each parent on the search path, one subtree-bounds test per child. In the
  `overlap-skipped` bench that costs about 15 ns per sibling (10,000 siblings in 138 to 153 µs). A parent with 10,000 children
  therefore costs about 150 µs per query when the point lies under its bottom child. A per-parent index needs at least
  20 B per child, which the 96 B node budget does not hold. Options with numbers: keep the scan; add a side index for
  parents above a width threshold, kept in a cold table outside the hot budget; or raise the budget to at least 112 B.
- Damage is not clipped to the viewport.
