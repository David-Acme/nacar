# Bridge from the VM to the scene

The bridge (`src/runtime/bridge/`, layer 5) connects a running [VM](vm.md) to a
[scene](../scene/scene.md). It builds one scene node per program element once, and after each
`Machine::commit()` it updates only the nodes whose geometry, fill or corners a changed slot
reaches. The geometry rules are in [ADR 0039](../../decisions/0039-element-geometry.md).

## Contract

- `Bridge::create(CreateParams{machine, scene, text, font})` returns a `Bridge`, or an error. It
  creates the nodes in tree order under `scene.root()`, then writes every value. `text` is the
  `frame::TextStore` that measures and lays out `Text` nodes, and `font` is the store's font id used
  for them. The store must outlive the scene and the bridge, and one bridge must own one store. The visual root element of the program maps to
  `scene.root()`, and the scene root is never removed.
- `Bridge::apply(changedSlots)` takes the span that `Machine::commit()` returns. The span holds
  representative slots, and the bridge expands each one to the member slots of its group through an
  index built once in `create`. `apply` does not allocate after `create`, and the allocation test
  `tests/alloc/runtime-bridge-alloc-test.cc` checks it.
- `Bridge::nodeOf(element)` gives the node of an element. It refuses with `bridge.unknown-element` when the
  element is out of range, and with `bridge.no-node` when the element is a state, which has no node.
- Property locals come from the catalog constants (`catalog::ITEM_*_LOCAL`, `RECT_*_LOCAL`, `TEXT_*_LOCAL`),
  and `element-catalog.cc` asserts at compile time that each constant names the property at its position.
  A reordered catalog does not build.
- `Bridge::textWrites()` counts the `setText` calls the bridge has made. `apply` calls `setText` only
  when a `Text` element's string or size differs from the value it last wrote.
- A failed `create` removes every node it made, so the scene is as it was before the call.

## Mapping

| Element | Node | Geometry | Other |
|---|---|---|---|
| The visual root (the one visual root) | `group`, the scene root | `width` and `height` if written, else the viewport | `x`, `y`, `inset` ignored |
| `Item`, `Toggle`, component instance | `group` | per the placement rule below | `Toggle` state is not drawn |
| `Rect` | `rect` | per the placement rule below | fill from `color`, corners from `radius` |
| `Text` | `text` node, resource = element index | measured by the scene from the text store | string from `text`, colour from `color` (the node fill), size from `fontSize` (14dp when unset) |
| State (a `state` component, role `state` in the blob) | no node | none; its locals are not geometry | its slots are read by bindings only |

A state does not count as a root, so a file may declare states beside its visual root. A state element
cannot have children, which the verifier enforces (see [vm.md](vm.md)).

Placement for a node that is not the root: `left` is `inset` when `inset` is written, else `x`;
`top` is `inset` when `inset` is written, else `y`; `right` and `bottom` are `inset` when it is
written, else automatic; `width` and `height` are the written value, else automatic. A written
property is one named by the element's explicit mask (see [emit.md](../compiler/emit.md)).

## Refusals

- `bridge.multiple-roots`: the program has more than one visual root element.
- `bridge.no-root`: the program has no visual root element.
- `bridge.unsupported-element`: an element kind with no node yet.
- `bridge.no-node`: `nodeOf` was asked for a state element, which has no node.
- Values the scene or layout rejects, such as a negative width, return that code unchanged.

## Open items

- A state cannot be an element in source: the checker refuses a `state` name as an element type
  (`check.unknown-element-type`). So a state is always a declaration, and the blob's role byte is the
  only thing that separates it from a visual root. A state instance inside a visual tree is therefore
  not reachable from source, and the bridge has no test that builds one from source.
- Glyph painting is not covered by a paint test. The bridge puts the text in the scene, and the
  frame display list must also receive the text store to draw it. No golden test checks Text pixels yet.
- The unchanged check is reached from `apply` with a reported slot. `Machine::commit()` reports a
  derived slot only when its value changed, so the check does not fire on a plain same-value write.
- A declared property with an initializer (`in property p: length = 3dp`) compiles to a binding, so
  the host cannot write it (`vm.not-a-source`). ADR 0039 does not change this.
