# 0039. Element geometry: x, y, inset and explicit properties

Status: Proposed, 2026-12-17 (E3 implementer). The owner accepts or changes it.

## Context

The bytecode VM (`src/runtime/vm`, [vm.md](../reference/runtime/vm.md)) holds each element's properties as slots. The element catalog (`src/runtime/catalog`) gives `Item` five geometry properties: `x`, `y`, `width`, `height` and `inset`, all `length`. `Rect`, `Toggle` and `Text` add their own properties after them. A slot always has a value, and an unset slot holds the catalog default, which is `0` for every geometry property. So the VM cannot tell an unset `inset` from `inset: 0`.

That matters for the bridge that turns a program into `scene::Scene` nodes (E3). Proposal §8 uses `inset` with `width` and `x`, and `inset: 0` is the common way to fill the parent. If an unset `inset` read as `0`, it would override every `x` and every size.

Two sources decide how the `.nac` geometry properties behave:

- QML `Item`: `x` and `y` are relative to the parent. The Qt documentation for `Item` says "The (x,y) position is relative to the parent" (https://doc.qt.io/qt-6/qml-qtquick-item.html, fetched 2026-12-17).
- CSS Positioned Layout Level 3: the `inset` shorthand sets all four edges (§3.2, https://www.w3.org/TR/css-position-3/). When `left`, `width` and `right` are all set on an absolutely positioned box, `right` is ignored in LTR. That rule comes from CSS 2.1 §10.3.7 and is carried into CSS Position 3 §6.1.

The proposal (§8, §10) gives the vocabulary `x`, `y`, `width`, `height`, `inset`, with no `margin`. ADR 0020 keeps the layout on Yoga, which places absolute children from `left`, `top`, `right`, `bottom`, `width` and `height`.

The spec's Switch example (§8) reads `track.height` and `track.width`, which are layout results. Feeding a layout result back into a binding is not designed yet. This record names that case as an open item.

## Decision

1. Explicit properties. The blob records, for each element, which of its geometry properties the program writes. A property is explicit when the emitter lowers a binding that writes its slot, or when it is one side of a two-way alias `a <=> path`. Both sides of an alias are writers, because both must be writable and they share one storage. The record is a 32-bit mask per element (blob version 4, see [vm.md](../reference/runtime/vm.md)). Bit `i` is the local property `i` of the element. A catalog element has a bit for each of its catalog properties. A non-state component element (a root or an instance) has bits for its five `Item` properties only, because its declared properties are not geometry. A state component has no `Item` properties, so it has no bits.

2. Placement. Every catalog element and every component instance that is not a root is `positionType absolute` in its parent.
   - `left` is `inset` if `inset` is explicit, otherwise `x`.
   - `top` is `inset` if `inset` is explicit, otherwise `y`.
   - `right` and `bottom` are `inset` if `inset` is explicit, otherwise automatic.
   - `width` and `height` are the explicit value, otherwise automatic.
   - Both `left` and `right` are set when `inset` is explicit. Layout then follows CSS over-constrained resolution, so with `width` set `right` is ignored in LTR.

3. The top root. The visual root of a program maps to `scene.root()`. Its `x`, `y` and `inset` have no effect, because the scene root cannot be moved (scene.md) and a relative offset would shift the whole scene. Its `width` and `height` are the explicit values, otherwise the viewport size that `Scene::update` lays out. A state root is not visual and maps to no node. A program with more than one visual root (a file that declares more than one visual component) is refused with `bridge.multiple-roots`, because choosing the scene's root is an application decision. That is an open item (see Open).

4. Checker. A binding that reads `x`, `y`, `width`, `height` or `inset` of an element where that property is not explicit is rejected with `check.unset-geometry-read`. The diagnostic is placed on the reading binding and names the element and the property. The reason is that the real value of an unset property is a layout result, and reading layout results is not designed. The check applies to any read, including a read of the scope's own root property and of a child element's property.

5. Mapping to scene nodes. A component root or an `Item` becomes a `group`. `Rect` becomes a `rect`, with its fill from `color` and all four corners from `radius`. `Toggle` becomes a hit-testable `group` with no visual; its `enabled` and `checked` are kept as state only. `Text` becomes a `text` node (see the Amendment of 2026-12-17).

6. Errors of the scene are not converted. A negative width, a negative radius or another invalid value returns the scene's or layout's own error code.

## Consequences

- A program that compiles today may stop compiling if it reads an unset geometry property. The spec's Switch example does, through `track.height` and `track.width`. The fix is to bind the property, which is what the author meant. The rule is tested by a fixture.
- The mask changes the blob format, so a version 2 blob is rejected. No blob is stored outside the build, and the fuzz corpus is regenerated.
- Each element grows from 12 to 16 bytes. A program at every count limit then needs 16 MiB plus 100 bytes, so `MAX_BLOB_BYTES` rises from 16 MiB to 17 MiB. No count limit changes. This is a judgment call of the implementer, listed for the owner.
- The `inset` default of `0` no longer decides placement, so `inset: 0` and no `inset` at all behave differently. That is the point of the record.

## Open

- Readback. A binding that reads a layout result (the spec's `track.height`, `track.width`) is rejected. Reading layout results needs a designed readback and a dependency on the layout pass. This is for F2, and the Switch example needs it.
- The scene root when a file declares several visual components. The bridge refuses the program. Choosing the entry component (for example the exported one) is a decision for F2.

## Amendment 2026-12-17: Text, component instances and state instances

Decision items 1, 3 and 5 and the Open items were updated in place to the current behaviour. This
record says why.

- Text. The bridge maps `Text` to a `text` node whose resource is the element index. The text store
  measures and lays it out. The string comes from `text`, the colour from `color` (the node fill), and
  the size from `fontSize` (14dp when unset). The earlier refusal with `bridge.unsupported-element` no
  longer applies to `Text`.
- Component instances. A component's root bindings now apply to every instance. The emitter lowers a
  declaration's binding in each instance copy, and an instance-site binding to the same property
  replaces it for that instance only. A property bound at neither keeps the catalog default and sets no
  mask bit. A property bound by the declaration sets its mask bit in every instance, so it is explicit
  for placement. A declaration that reads its component's own property reads the instance's value. The
  checker counts an instance's geometry as set when the component's declaration binds it.
  Judgement call for the owner: an instance-site `when` whose condition is false gives the zero
  default, as a `when` inside one frame already does, and does not fall back to the declaration.
- State instances. A `state` cannot be an element type in source. The checker refuses it with
  `check.unknown-element-type`, so no state instance can be written, and that closes the open item. The
  blob still records each element's role (byte 1 of its entry: `0` visual, `1` state, blob version 4).
  So a state is never a visual root, and its locals are never read as geometry. The bridge creates no node
  for it, and `nodeOf` refuses it with `bridge.no-node`. A file may declare a state beside its one visual
  root. A state has no children, and the verifier rejects one (`vm.bad-element-role`), so no element can
  sit under a state.

## Sources

- QML `Item` documentation, `x` and `y` relative to the parent: https://doc.qt.io/qt-6/qml-qtquick-item.html (fetched 2026-12-17).
- CSS Positioned Layout Level 3, §3.2 (`inset` shorthand) and §6.1 (over-constrained rule, with CSS 2.1 §10.3.7): https://www.w3.org/TR/css-position-3/ (fetched 2026-12-17).
- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §8 (the Switch example and the vocabulary), §10 (layout, no `margin`).
- ADR [0020](0020-flex-layout-yoga.md) (Yoga places absolute children), ADR [0008](0008-nac-bytecode-execution-path.md), ADR [0022](0022-nac-syntax-and-types.md), ADR [0024](0024-reactivity-and-memory.md), ADR [0035](0035-color-type.md).
- `docs/reference/scene/scene.md` (the scene root cannot be moved), `docs/reference/layout.md` (`inset` and `automatic`).
