# nacar::layout

Module `layout`: `include/nacar/layout/{layout-errors,layout-tree,measure,style}.hxx` and `src/layout/`.
Its public headers do not include Yoga. The engine is Yoga 3.2.0 from Conan Center (`yoga/3.2.0` in `conanfile.py`,
MIT), linked privately by `src/layout/`.

## LayoutTree

`nacar::LayoutTree` owns its nodes. Callers hold `nacar::NodeId` values, not pointers. Create nodes with
`createNode()`, attach them with `insertChild(ChildPlacement{.parent, .child, .index})`, and detach with
`removeChild(parent, child)`.

- A node has one parent at most. A node that has a parent is rejected by `insertChild`.
- `removeChild` destroys the removed node and its whole subtree. Their ids become invalid.
- A `NodeId` carries a slot and a generation. Reusing a freed slot gives a new generation, so an old id is never
  accepted again, even when its slot is reused.
- `liveNodes()` counts the nodes currently owned by the tree.

Every operation returns `nacar::Result<T>` and never throws. Errors are listed below.

## Style

`nacar::Style` is a plain struct with defaults equal to Yoga's defaults (`display` flex, `positionType` relative,
`flexDirection` column, `alignItems` stretch, `alignContent` flex-start, `flexShrink` 0, and so on). Set it with
`setStyle(node, style)`, which validates the whole struct before it changes anything.

- `Length` is `{unit, value}` with `unit` one of `points`, `percent` or `automatic`. Sizes accept `automatic`.
  Padding, border, gap and fixed sizes do not.
- `Edges<T>` has `left`, `top`, `right`, `bottom`, `start` and `end`. `start` and `end` are optional. When unset they
  have no effect, and when set they take precedence over `left` and `right` in the matching direction, as in Yoga.
- `inset` accepts `automatic`. It means no offset on that side.
- `Gap` has `row` and `column`. It does not have per-edge values.
- `minWidth` and `minHeight` set to `automatic`, and `maxWidth` and `maxHeight` set to `automatic`, mean no limit.
- `aspectRatio` is `std::optional<float>`. When set it must be finite and greater than zero. Yoga treats zero as
  automatic, so nacar rejects zero instead.
- `border` is in points only.
- An `automatic` length takes no value, so its `value` must be 0. Any other value is rejected with
  `layout.unsupported-value` on that field.

`margin` is intentionally absent: spacing between siblings is `gap`, and space inside a container is `padding`.

`style(node)` returns what `setStyle` stored, field by field. The module keeps no copy of the style: it reads the
values back from the Yoga node. The one exception is the unit of `gap`, which Yoga does not return, so the node keeps
the unit of each gap (a few bits). Each node costs one Yoga node and one 32-byte slot of the tree's storage.

## Supported subset

- Display: `flex`, `none`.
- Position: `relative`, `absolute`, with insets.
- Flex: direction (column, column-reverse, row, row-reverse), wrap (no-wrap, wrap, wrap-reverse), justify content,
  align items, align self, align content, grow, shrink, basis.
- Alignment values: items accept flex-start, center, flex-end, stretch and baseline. Self also accepts automatic.
  Content accepts flex-start, center, flex-end, stretch, space-between, space-around and space-evenly. Baseline is
  not valid for content.
- Size: width, height, min and max in points, percent or automatic.
- Box: padding, border, gap, aspect ratio.
- Overflow: visible, hidden, scroll.
- Direction: `ltr` or `rtl` for `compute`. `inherit` is valid on a style and is not valid as a compute direction.

## Unsupported

- Grid. Yoga 3.2.0 has no grid API. Its `Display` enum has only flex, none and contents, and grep of the tag finds no
  grid layout code. Yoga has grid work in progress, not released: facebook/yoga
  [PR #1865 "CSS Grid"](https://github.com/facebook/yoga/pull/1865), react-native
  [PR #55665 "CSS Grid 1/8"](https://github.com/facebook/react-native/pull/55665), and react/yoga
  [PR #1923 "CSS Grid algorithm 1/N"](https://github.com/react/yoga/pull/1923), with parts 2/9 to 9/9 in the same
  series. The status of each part was not confirmed against the live pages, so it is not reported as merged or open.
- Display `contents`, the static position type, box-sizing and `position: static` are not exposed. nacar never writes these Yoga values, so `style()` never reads them; a node that held one would abort instead of reading back as a default.
- Baseline measure hook: not provided. Measured leaves report one size.
- Text layout: the module does not shape or wrap text. A measure function supplies the size.

## Measure

A leaf node takes a measure function with `setMeasure(node, measure)`. A `MeasureFunction` is a plain struct with
`callback`, a `MeasureCallback` (`Size (*)(void* context, const MeasureRequest& request)`), and `context`, a `void*`
that the module passes to `callback` unchanged. The request holds a width and a height `Constraint`, each with a
`MeasureMode` (`exactly`, `atMost` or `undefined`) and a `points` value. A node with a measure function cannot have
children.

A `callback` that is null is an empty function, and `setMeasure` rejects it with `INVALID_MEASURE`. The caller owns
`context` and must keep it alive while the node has this measure function: until `setMeasure` replaces it, or the node
is removed. The module does not allocate for a measure function.

A measure result that is negative or not finite makes `compute` return `INVALID_MEASURE`. The leaf stays dirty, so the
next `compute` calls its measure again. The frames after a failed `compute` are unspecified until the next successful
`compute`: they are not the frames of the last successful pass, and a caller must not read them as a layout.

## Compute

`compute(ComputeOptions{.root, .availableWidth, .availableHeight, .direction, .pointScale})` lays out the tree below
`root`. `root` must not have a parent. Absent available sizes mean undefined. `pointScale` defaults to 1.

After `compute`, `nodeLayout(node)` returns a `NodeLayout` with:

- `frame`: `x`, `y`, `width`, `height` in points, relative to the parent. Yoga coordinates.
- `padding` and `border`: resolved values as `Insets`.
- `changed`: whether the node was laid out again in this pass.

`display: none` gives a zero frame.

## Dirty handling

A node is dirty after its style changes to a different value, after `setMeasure`, and after `markDirty`. An identical
`setStyle` does not dirty a node. `isDirty(node)` reports the state. `compute` re-measures only leaves whose content
changed; a leaf that is not dirty and keeps its constraints is not measured again.

`compute` clears the `changed` flags of all nodes before each pass, which is linear in the number of nodes.

## Rounding

Layout values are rounded to the pixel grid of `pointScale`. Every frame edge lands on a whole device pixel: for
example, a width of 10.3 with a scale of 2 becomes 10.5 (21 pixels). Measured leaves are rounded the same way.
Changing `pointScale` on a tree rescales it on the next `compute`. Tests check the grid at scales 1, 1.5, 2 and 3.

## Errors

Errors are `nacar::layout_errors` definitions. Each style or option failure lists the offending fields as
`FieldError{field, rule}`, and `rule` is the specific definition below.

| Definition | Code | Returned for |
| --- | --- | --- |
| `INVALID_STYLE` | `layout.invalid-style` | `setStyle` with at least one invalid field |
| `INVALID_OPTIONS` | `layout.invalid-options` | `compute` with an invalid option |
| `INVALID_NODE` | `layout.invalid-node` | an unknown or removed id |
| `CYCLE` | `layout.cycle` | `insertChild` that would create a cycle |
| `ALREADY_ATTACHED` | `layout.already-attached` | `insertChild` of a child that has a parent |
| `NOT_CHILD` | `layout.not-child` | `removeChild` of a node that is not a child of `parent` |
| `INDEX_OUT_OF_RANGE` | `layout.index-out-of-range` | `insertChild` index past the last child |
| `MEASURED_HAS_CHILDREN` | `layout.measured-has-children` | children under a measured node, or a measure on a parent |
| `NOT_MEASURED` | `layout.not-measured` | `markDirty` on a node without a measure function |
| `NOT_ROOT` | `layout.not-root` | `compute` on a node that has a parent |
| `INVALID_MEASURE` | `layout.invalid-measure` | an empty measure function, or a negative or non-finite size |
| `NOT_FINITE` | `layout.not-finite` | a field value that is NaN or infinite |
| `NEGATIVE` | `layout.negative` | a negative value where only non-negative values are allowed |
| `NOT_POSITIVE` | `layout.not-positive` | a value that must be greater than zero |
| `UNSUPPORTED_UNIT` | `layout.unsupported-unit` | `automatic` where the field does not allow it |
| `UNSUPPORTED_VALUE` | `layout.unsupported-value` | an enum value that is known but not valid for that field, or a value other than 0 on `automatic` |
| `UNKNOWN_VALUE` | `layout.unknown-value` | an enum value or unit outside its range |

## Ported Yoga fixtures

The tests port fixtures from Yoga 3.2.0. Where a fixture placed a child with an outer offset, it was rewritten with
`inset`, `padding`, `alignSelf` or a wrapper node. A fixture was removed when its subject has no equivalent here.

| Fixture | Result | Reason |
| --- | --- | --- |
| `flex_direction_row_reverse_start_padding` | rewritten | The start offset is the start padding of a wrapper node, which is the compute root. Frames are the same in both directions. |
| `align_stretch_with_row_reverse` | rewritten | The side spacing of the first child is the padding of a wrapper node. Its x is now relative to the wrapper; the absolute x is the same. |
| `start_inset_offset` | rewritten | One child with a relative start inset. Frames are the same in both directions, since no sibling moves. |
| `auto_sides_as_align_self_center` | rewritten | Two equal auto sides on the cross axis centre the child, as `alignSelf` center does. Frames are the same. |
| `YGAutoTest` fixture with an auto side on one edge | removed | In LTR the child sits on the right and in RTL it sits on the right too. No single alignment value gives both results. |
| Auto sides on the top and bottom of a child in a column | removed | The free space is shared between two siblings, so a rewrite would need insets computed from it by hand. |
| Fixture that checks spacing stays out of the max width | removed | It tests spacing alone. An inset moves the child in RTL, so the upstream RTL frame would not match. |

## Allocation

The `layout-alloc` test runs a `LayoutTree` of 2000 nodes through 300 passes, each a `setStyle` and a `compute`, and counts
every `operator new` in the window (`tests/alloc/layout-alloc-test.cc`). A second case runs a six-level tree of 976 nodes
through the same passes and checks that its frames equal those of a fresh layout of the same tree. The `scene-alloc` test
runs the same trees through `Scene::update` (`tests/alloc/scene-alloc-test.cc`).

Stock Yoga 3.2.0 allocates on every pass that lays out a container with children. In a Debug build the 2000-node tree
allocated 481 times over 300 passes (1.6 per pass) and the six-level tree 17773 times (59 per pass). All of them come from
`calculateFlexLine` (`algorithm/FlexLine.cpp`), which declares the list of items of each flex line and reserves it,
`itemsInFlow.reserve(node->getChildCount())`. The call-stack capture of the window shows no other source, and nacar's own
code allocates nothing on this path.

With the local patch (see Decision), in the same Debug build:

| Window | Stock Yoga 3.2.0 | Local patch |
| --- | --- | --- |
| 2000-node tree, 300 passes | 481 | 0 |
| Six-level tree, 300 passes | 17773 | 0 |
| First layout pass after build, six-level tree | not measured | 0 |
| Scene, 2000-node tree, 300 passes | 481 | 0 |
| Scene, six-level tree, 300 passes | 17776 | 0 |
| Scene, first `update` after build, six-level tree | not measured | 0 |

Both alloc tests assert zero for every window above. The nested layout case also checks the frames after its passes
against a fresh layout. That check cannot see a change that is wrong in the same way in both layouts, so the frames are
also checked against expected values by `tests/unit/layout-yoga-fixtures-test.cc`.

## Decision

Keep nacar on Yoga 3.2.0 and carry one local patch. The patch is built by a local Conan recipe variant, `yoga/3.2.0-nacar.1`,
in `conan/recipes/recipes/yoga/`. The recipe downloads the tag's archive of Yoga 3.2.0 and applies two patches:
`0001-delete-tests.patch` (removes the test targets, as ConanCenter's recipe does) and `0002-flex-line-items-per-node.patch`
(the change). The root `conanfile.py` requires `yoga/3.2.0-nacar.1`. The variant is a pre-release of 3.2.0 under semver,
so it sorts below 3.2.0 and a version range such as `[>=3.2.0]` does not select it.

The patch changes four files:

- `node/Node.h`, `node/Node.cpp`: each node owns `flexLineItems_`, a `std::vector<Node*>`. The move constructor carries it
  along with `children_`, and `insertChild` reserves it to the capacity of `children_`. The growth therefore happens when the
  tree is built, not in a layout pass.
- `algorithm/FlexLine.h`, `algorithm/FlexLine.cpp`: a flex line refers to its container's list instead of owning a new one.
  `calculateFlexLine` clears the list and reserves `childCount`, which does nothing after `insertChild`.

The list lives in the container's node. It is not local, static or thread-local, and its placement is safe under
reentrancy. A flex line is used only inside its container's STEP 4 loop iteration. The layout of a child container runs
inside that iteration and uses the child's list, never its parent's. A node cannot be its own descendant, since nacar's
layout tree rejects cycles (`src/layout/layout-tree.cc`). Two trees never share Node objects, so trees on different threads
share no list.

Memory: a container's list has the capacity of its `children_` (8 bytes per slot) and is released with the node.
`sizeof(facebook::yoga::Node)` grows from 584 to 608 bytes, the size of the `std::vector` object.

Options weighed:

- Through how nacar calls Yoga: none found. Yoga has no option that avoids the allocation, and skipping the layout of
  containers is not possible, because a size change has to reach them.
- An upstream fix: none found. A scan of Yoga's issues (all states) for the allocation terms matched nothing, and the main
  branch at `b38f93241e` (checked 2026-12-10) still has the reserve. The allocation is reported upstream as
  [react/yoga#2232](https://github.com/react/yoga/issues/2232), with a reproducer and two measured variants.
- A flex line as an iterator range over the container's children, without a per-node list. On Yoga's main branch it
  allocates nothing and keeps `sizeof(Node)`, but Cachegrind counts about 4.5 % more instructions per pass on flat trees
  of 2000 children (0.8 % on the six-level tree), where the per-node list costs 0.2 %. On 3.2.0 it would also allocate
  in trees with `display: contents` children, read from the source and not measured: 3.2.0's `LayoutableChildren`
  iterator keeps a `std::forward_list` backtrack stack, and copying a line's iterators copies that stack. Not chosen
  for 3.2.0.
- The local patch, chosen. It keeps a fork of Yoga's source in this repository, and it relies on the item list being
  reused, which Yoga does not promise.
- Leaving it: the layout pass allocates one buffer per flex line, the counts above.

Verification of the patch: the Yoga gtest suite on the patched sources ran 784 tests, 767 passed, 0 failed, 17 skipped,
the same as on the unpatched sources. Mutants of the patch, each rebuilt through the recipe, are listed next.

Each mutant changes one thing in the patch, is re-exported as its own recipe revision, and is built through the recipe
(`conan install`, Debug). Its alloc and unit layout binaries are then run. The killing test is the first test case that
fails on the mutant and passes on the patch.

| Mutant | Change | Killed by |
| --- | --- | --- |
| M1 `no-insert-reserve` | `insertChild` does not reserve the list | `layout-alloc`, "layout passes on a nested tree of six levels allocate nothing, and match a fresh layout" (first pass: 256, not 0); `scene-alloc`, "layout passes on a nested tree of six levels allocate nothing" (first update: 256). Unit layout suite passes (101 cases). |
| M2 `no-clear` | the list is not cleared per flex line | `layout-alloc`, the same nested case (first pass: 927, not 0). `scene-alloc`, the 2000-node and nested cases. Unit layout fixtures: 32 of 70 cases fail, 121 assertions. The nested pass then ran for more than 20 minutes at full CPU, so the list growth is also visible as a hang. |
| M3 `drop-capacity` | the list gives up its capacity each call (`shrink_to_fit`) | `layout-alloc`, the 2000-node case (steady state) and the nested first pass; `scene-alloc`, the 2000-node case, the nested first update, and the worst-case update. Unit layout suite passes. |
| M4 `shared-static-buffer` | every container uses one static list | `layout-alloc`, the 2000-node case (the layout `REQUIRE`, line 171) and the nested frame-match check (line 248: 928 mismatches against a fresh layout). `scene-alloc` fails at its `setFill` `REQUIRE` (line 59) and then aborts with SIGABRT. Unit fixtures: `align_stretch_with_row_reverse` and `flex_direction_row_reverse_start_padding` fail. |
| M5 `parent-buffer` | a child uses its parent's list | `layout-alloc` and `scene-alloc` abort with SIGABRT on Yoga's style-pool assertion (`StyleValuePool.h:56`) at the tree-build `REQUIRE` of the 2000-node case (lines 73 and 59), before any frame is compared. Unit fixtures: `flex_direction_row_reverse_start_padding` and `align_stretch_with_row_reverse` fail. |

M1 and M3 pass the layout unit suite (101 cases), so only the alloc tests catch them. M2, M4 and M5 change the layout
results or crash it, and the unit fixtures catch them. The frame-match check catches M4, because its shared list gives
the incremental tree different frames from a fresh one. A change that is wrong the same way in both trees passes that
check, so the expected-frame fixtures remain the oracle for it.

## Upstream write-up (not filed)

Not filed. The owner decides whether to propose this to Yoga. The text below is ready to paste into an issue or pull
request, with the change described above.

Title: `calculateFlexLine` allocates a new item list for every flex line on every layout pass

`calculateFlexLine` declares `std::vector<yoga::Node*> itemsInFlow` and reserves `node->getChildCount()` entries for each
flex line. A layout pass therefore allocates once per flex line of every container with children, even when nothing
changed. On a 2000-node flat tree, 300 passes of one `setStyle` and one layout allocate 481 times; on a six-level tree of
976 nodes, 17773 times.

Proposed change: keep the list in each `Node`, clear it per line, reserve it in `insertChild` to the capacity of
`children_`, and have `FlexLine` refer to it. The list is used only inside its container's line loop, and a child's layout
uses the child's own list. With the change, both counts are zero, and the gtest suite gives the same results as before.

## Upgrade path

`layout-alloc` and `scene-alloc` assert zero. On stock Yoga 3.2.0 they fail with 481 and 17773, which is the signal to
check the local recipe. If Yoga ships an equivalent change, retire the recipe variant and the tests keep asserting zero.
