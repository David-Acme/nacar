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
- Display `contents`, the static position type, box-sizing and `position: static` are not exposed.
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

A measure result that is negative or not finite makes `compute` return `INVALID_MEASURE`. The leaf stays dirty, so the next `compute` calls its measure again.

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
every `operator new` in the window (`tests/alloc/layout-alloc-test.cc`). A pass over a single leaf allocates nothing.
The tree allocates 481 times over 300 passes, 1.6 per pass. The scene test measures the same 481 on the same tree
(`tests/alloc/scene-alloc-test.cc`), so the scene adds no allocation of its own.

All 481 come from one site in Yoga 3.2.0: `calculateFlexLine` (`algorithm/FlexLine.cpp`) reserves the list of items in
one flex line, `itemsInFlow.reserve(node->getChildCount())`. It runs once per flex line of each container that has
children. The call-stack capture of the window shows no other source, and nacar's own layout code allocates nothing on
this path.

Both tests assert the exact count, so a change in either direction fails. The leaf case asserts zero.

## Not decided

The zero-allocation layout pass that proposal §22 asks for is not met. The remaining allocation is Yoga's flex-line item
list (above). Three options were weighed:

- Through how nacar calls Yoga: none found. The allocation depends on each laid-out container having children, and Yoga
  has no option that avoids it. Skipping the layout of those containers is not possible, because a size change has
  to reach them.
- A patch to Yoga 3.2.0 in a local recipe variant under `conan/recipes/`. The smallest candidate keeps the item list in
  the container node and lends it to `calculateFlexLine` (`algorithm/FlexLine.h`, `algorithm/FlexLine.cpp`,
  `node/Node.h`), which is about a dozen lines. It is not applied. No upstream pull request or issue for it was found to
  cite (web searches for `calculateFlexLine` allocation and `itemsInFlow` found no matching issue or pull request), and a
  recipe variant changes the Conan cache that other checkouts share.
- Leaving it: the layout pass allocates one buffer per flex line, the count above.

Upgrade path: when Yoga changes `calculateFlexLine` or moves to a release that does, re-run `layout-alloc` and
`scene-alloc`. Both fail on any change of the exact count, which shows whether the buffer is gone, and the count
constant moves with it.

Owner decision: accept one allocation per flex line until the layout engine changes, or take the patch above as a local
recipe and name its upstream pull request.
