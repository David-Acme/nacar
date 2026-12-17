# Bridge from the VM to the scene

The bridge (`src/runtime/bridge/`, layer 5) connects a running [VM](vm.md) to a
[scene](../scene/scene.md). It builds one scene node per program element once, and after each
`Machine::commit()` it updates only the nodes whose geometry, fill or corners a changed slot
reaches. The geometry rules are in [ADR 0039](../../decisions/0039-element-geometry.md).

## Contract

- `Bridge::create(machine, scene)` returns a `Bridge`, or an error. It creates the nodes in tree
  order under `scene.root()`, then writes every value. The root element of the program maps to
  `scene.root()`, and the scene root is never removed.
- `Bridge::apply(changedSlots)` takes the span that `Machine::commit()` returns. The span holds
  representative slots, and the bridge expands each one to the member slots of its group through an
  index built once in `create`. `apply` does not allocate after `create`, and the allocation test
  `tests/alloc/runtime-bridge-alloc-test.cc` checks it.
- `Bridge::nodeOf(element)` gives the node of an element, or nothing when the element is out of range.
- A failed `create` removes every node it made, so the scene is as it was before the call.

## Mapping

| Element | Node | Geometry | Other |
|---|---|---|---|
| Component root (the first root) | `group`, the scene root | `width` and `height` if written, else the viewport | `x`, `y`, `inset` ignored |
| `Item`, `Toggle`, component instance | `group` | per the placement rule below | `Toggle` state is not drawn |
| `Rect` | `rect` | per the placement rule below | fill from `color`, corners from `radius` |
| `Text` | refused with `bridge.unsupported-element` | | waits for the scene text API |

Placement for a node that is not the root: `left` is `inset` when `inset` is written, else `x`;
`top` is `inset` when `inset` is written, else `y`; `right` and `bottom` are `inset` when it is
written, else automatic; `width` and `height` are the written value, else automatic. A written
property is one named by the element's explicit mask (see [emit.md](../compiler/emit.md)).

## Refusals

- `bridge.multiple-roots`: the file declares more than one component.
- `bridge.no-root`: the program has no root element.
- `bridge.unsupported-element`: an element kind with no node yet (`Text`).
- Values the scene or layout rejects, such as a negative width, return that code unchanged.

## Open items

- A state component instance is mapped as a `group` like a visual component, and its locals 0 to 4
  are read as geometry. The blob does not record which component elements are states, so the bridge
  cannot tell them apart. A state instance in a visual tree needs a per-element kind in the blob.
- A declared property with an initializer (`in property p: length = 3dp`) compiles to a binding, so
  the host cannot write it (`vm.not-a-source`). ADR 0039 does not change this.
