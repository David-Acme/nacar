# Emitter

The emitter turns a checked `.nac` component into a `vm::Program` (`src/compiler/emit/`,
layer 7). It is the compiler half of the bytecode path of
[ADR 0008](../../decisions/0008-nac-bytecode-execution-path.md). The runtime half is in
[vm.md](../runtime/vm.md).

The entry point is `nacar::emit::emitProgram(parsed, checked)`. It reads the parse tree and
the `SemanticModel` of [check.md](check.md) and never reparses text. It refuses input that
has parse or checker diagnostics, so every program it returns was accepted by the checker.

## Pipeline

1. `checkInput`: parse diagnostics give `emit.parse-errors`; checker diagnostics give
   `emit.checker-errors`. The model is then checked against the source and against itself:
   every span, index and count must fall inside its table, the source, or the program limits.
   A component's root must be its own component element, which is what lets name lookup
   treat the root as a component without checking its kind again. A violation gives
   `emit.inconsistent-input`, or `emit.too-large` for a count limit. The check runs before
   any table is built, so no index is used unchecked.
2. `buildTables`: maps each identifier and property to its owner, and each binding span to
   its binding.
3. `buildSlotTypes`: one `ValueType` per slot. A slot whose checker type has no runtime
   representation gives `emit.unsupported-type`.
4. `markWriters`: decides which binding writes each slot group. See "Writers" below.
5. `emitBindings`: lowers each binding to a stack program.
6. `buildElements`: builds the element tree and checks the default conflicts. See [Element tree](#element-tree).
7. `checkLimits`: refuses output that exceeds the limits in the table below.

## Slots and groups

A slot is `element.firstSlot + local`, using the checker numbering. The checker gives each
element its locals:

- `Item` has `x`, `y`, `width`, `height`, `inset`, all `length`. The root element of a
  non-state component therefore occupies slots 0 to 4.
- `Rect` adds `radius`. `Toggle` adds `enabled` and `checked`, both `bool`.
- A non-state component's declared properties follow its root element's slots, in
  declaration order. A state component has no root element slots.

A checker storage group (for example a two-way binding `checked <=> root.flag`) becomes one
slot group. The representative is the smallest slot of the group. The program stores the
group in `groups[slot]`, and every operand that reads or writes a slot uses the
representative.

## Writers

Each group has at most one writer, which is a binding. The rules:

- An assignment is a writer. An initializer is a writer when no assignment writes the same
  group.
- An initializer superseded by an assignment on the same group is not lowered.
- Two initializers on one group, with no assignment, give `emit.duplicate-writer`.
- A handler binding gives `emit.handler-binding`. A binding that writes an opaque element
  property gives `emit.opaque-write`.

A group without a writer is a source. The host writes sources through the machine
([vm.md](../runtime/vm.md)).

## Lowering

Each binding becomes one run of instructions that leaves exactly one value of the target's
type.

| Source | Lowering |
|---|---|
| Number with unit `dp` | Micro-dp `int64` (`10dp` is `10000000`). |
| Number with unit `s` or `ms` | Milliseconds (`1s` is `1000`). |
| Zero literal `0` | Takes the unit of its context. In a comparison it takes the other operand's unit. |
| Name | `load` of its representative slot. |
| `+`, `-` on units | `add`, `subtract`, same unit. |
| `*`, `/` | Only a unit with a zero literal, as the checker allows. The result is the unit. |
| Unary `-` | `negate`. |
| `== != < <= > >=` | Booleans from units or zero, `==` and `!=` also on booleans and strings. |
| `&&`, `||`, `!` | `logicalAnd`, `logicalOr`, `logicalNot`. Both operands are evaluated. |
| `+` on strings | `concatenate`. |
| `c ? a : b` | Condition, `jumpIfFalse`, `a`, `jump`, `b`. |
| `when cond { x: e }` | Lowered as `cond ? e : zero` with the zero of the target's type. |

Jump operands are absolute: the target instruction index multiplied by 8. The emitter writes
them after the target is known, through `patch`.

## Element tree

`buildLayout` emits one `vm::Element` for each model element, in pre-order. Each entry holds `catalogIndex`, which is empty for a component root or a component instance; `parent`, which is the parent's index or `NO_PARENT` for a root; and `firstSlot`. An element's slots run to the next element's `firstSlot`, or to the end of the slot table for the last element.

Each entry also holds `explicitMask`, which `buildMasks` sets after the bindings are lowered. Bit `i` is set when the program writes local property `i`: a lowered binding targets its slot, or the slot is a side of a two-way alias. A catalog element has a bit for each catalog property. A non-state component has bits for its five `Item` properties only, and a state component has none. The mask is the blob's field of [vm.md](../runtime/vm.md), and [ADR 0039](../../decisions/0039-element-geometry.md) gives its meaning. A superseded initializer and a binding that instance expansion does not lower set no bit, so the mask says what the program writes. Each entry also holds `role`: a state component's root is `state`, and every other element is `visual`. A state has no catalog kind and no mask bits, and the bridge creates no node for it.

The tree is a forest with one root per component declaration. A nested component instance is expanded under its instance element. The instance element takes the component's root (empty `catalogIndex`), the component's own slots follow it, and the component's subtree is copied beneath it with its slots after those. The copied bindings are lowered like the original's, and the component's root bindings are lowered in each copy too, so a declaration reaches every instance. A root binding is skipped for an instance that binds the same property at its site (an assignment, an initializer or an alias side), and the instance's binding replaces it. An instance-site `when` whose condition is false gives the zero value, as a `when` inside one frame does, and does not fall back to the declaration. This is a judgement call, listed in [ADR 0039](../../decisions/0039-element-geometry.md). The host's bindings to the instance's own properties (for example `label: "new"`) bind the instance's slots. A property bound at neither keeps the catalog default and sets no mask bit, and a property bound by the declaration sets its mask bit in every instance. A component that instantiates itself, directly or through other components, is refused with `emit.recursive-instance`, because its expansion never ends. An opaque (imported) element is refused with `emit.opaque-element`. An element kind the emitter does not know is `emit.malformed-tree`. More than `MAX_ELEMENTS` elements is `emit.too-large`.

## Limits

The limits are named constants in `src/runtime/vm/program.hxx`. The emitter refuses output
above the five count limits with `emit.too-large`. The blob encoder checks the string and
byte limits, and the blob decoder and the verifier check every limit again.

| Constant | Value |
|---|---|
| `MAX_SLOTS` | 65536 |
| `MAX_CONSTANTS` | 65536 |
| `MAX_STRING_BYTES` | 1 MiB |
| `MAX_CODE_INSTRUCTIONS` | 1048576 |
| `MAX_BINDINGS` | 65536 |
| `MAX_DEPENDENCIES` | 1048576 |
| `MAX_STACK_DEPTH` | 64 |
| `MAX_BLOB_BYTES` | 17 MiB |

The parser counts one nesting level for each body, expression, binary or unary operator, and
parenthesis, up to 96. A source expression reaches at most 95 levels below its root, so the
emitter's `emit.too-deep` check, which allows 96, never refuses it. The operand stack grows
only when a right operand is parenthesized, and each such step costs two parser levels, so a
source expression stays under `MAX_STACK_DEPTH`. Both `emit.too-deep` and
`emit.stack-too-deep` are therefore reached only by a hand-built tree. The calibration test in
`compiler-emit-input-test.cc` emits every accepted source shape at its deepest.

## Errors

| Code | When |
|---|---|
| `emit.parse-errors` | The parse tree has diagnostics. |
| `emit.checker-errors` | The checker has diagnostics. |
| `emit.handler-binding` | A handler (`onX: ...`) is bound. |
| `emit.opaque-read` | A value is read from an imported (opaque) element or import. |
| `emit.opaque-write` | A binding writes an opaque element property. |
| `emit.unsupported-type` | A declared type has no runtime representation yet (`instant`, `date`, `money`). |
| `emit.call` | A call is used inside an expression. Calls in expressions are not built yet. |
| `emit.not-a-value` | An element or component is used as a value. |
| `emit.unresolved-name` | A name the checker accepted does not resolve in the emitter's own table. This signals a mismatch between the two. |
| `emit.type-mismatch` | An expression does not have the type its target requires. |
| `emit.duplicate-writer` | Two initializers write one group. |
| `emit.stack-too-deep` | An expression needs more than `MAX_STACK_DEPTH` values. Not reachable from source. |
| `emit.too-deep` | An expression tree nests more than 96 levels below its root. Not reachable from source. |
| `emit.inconsistent-input` | The model names a span, index or count that the source or its own tables do not hold. Reached only by a hand-built or mutated pair. |
| `emit.malformed-tree` | A tree node has a shape the emitter does not accept: a missing or extra child, a token that is not valid for the node, or a non-expression operand. Reached only by a hand-built tree. |
| `emit.recursive-instance` | A component instantiates itself, directly or through other components, so its expansion never ends. The one instance the emitter refuses; the checker has no recursion check. |
| `emit.opaque-element` | An opaque (imported) element is in the tree. Refused until opaque elements are lowered. |
| `emit.too-large` | A limit above was exceeded. |

## Judgment calls

- A `0` in a comparison or conditional takes the unit of the other side. The checker
  accepts it, and the emitter needs a unit to choose an instruction type.
- A `when` with no `else` uses the zero value of the target type as its default. The
  catalog defines no per-property defaults.
- An initializer is a derived binding, not a writable initial value. A host cannot write
  a property that has an initializer. The machine refuses the write with
  `vm.not-a-source`, because ADR 0008 fixes the dependencies at compile time.
- Models, `animate` and callback declarations emit nothing. Their slots, if any, remain
  present, and their values are not computed.
- Division by zero yields 0 at run time. Overflow saturates. Both are runtime rules, and
  the [VM reference](../runtime/vm.md) records them.
- The element tree is a forest with one root per component declaration. The brief asked for exactly one root, but a file can declare several components, and each needs its own root.
- Catalog defaults are not in the blob. The machine applies the default of each writable slot when it is constructed. A per-slot default field in the blob would not fit the `MAX_BLOB_BYTES` budget (see the [VM reference](../runtime/vm.md)).
- `Text.fontSize` defaults to 14dp, which the proposal does not give. Material Design 3 body text is 14sp, taken from third-party copies of the spec, since the canonical page was not fetched. CSS `font-size` starts at the keyword `medium`, which CSS Fonts 4 does not fix to a pixel value. 14dp is kept. Whether `fontSize` should be sp, which follows the user's text scale, is open.
- `Toggle.enabled` keeps its zero default, as it did before this change.
- A two-way alias `a <=> path` is one storage group, and the group starts with the catalog default of `path`, the right-hand side. The left side `a` has no default of its own. QML says the same for `property alias`: the alias "does not allocate a new, unique storage space" and "assigns no value" (Qt 6, object attributes). Slint says the same for `<=>`: "The initial value of the linked pair is the value of the right-hand side" (Slint reference, two-way bindings). Element order does not change the result: `valid-alias-rect-default` and `valid-alias-text-default` declare the left side first, so the right side is the later and larger slot, and the rule is not the smallest slot. The machine applies only the representative's default, so the group has one default. An explicit initializer on either side of an alias is a checker duplicate (`check.duplicate-binding`), so the rule never has to choose between an initializer and a default.

## Tests

- `tests/unit/compiler-emit-lowering-test.cc` checks exact instruction listings for each
  rule above, the error codes, and the superseded and duplicate writer cases. It also checks
  the element table of a nested instance, the recursive instance refusal, and the representative
  of a two-way colour alias in both orders.
- `tests/unit/compiler-emit-golden-test.cc` runs every `tests/data/nac/check/valid-*.nac`
  through parse, check, emit, blob, load and commit. The expected values are in
  `tests/data/nac/emit/*.values`. Five inputs whose bindings are not lowered yet are pinned
  to their emit error.
- `tests/unit/compiler-emit-property-test.cc` generates typed expressions, checks them
  against an independent oracle after load and commit, and checks that each binding's
  `load` operands equal its dependency groups.
- `tests/unit/compiler-emit-hello-test.cc` compiles the Hello example, verifies, loads and runs it, and checks the element tree and slot values after `start()`.
- `tests/unit/compiler-emit-instance-test.cc` checks a component's root bindings in each instance: a declaration alone, the instance's override, the keep-the-default and mask cases, a nested instance, a declaration that reads the component's own property, and a declared initializer.
- `tests/unit/compiler-emit-lowering-test.cc` checks the element table in pre-order, the instance refusal and the default conflict cases. The `[mask]` cases check the explicit mask of a catalog element, a root, a two-way alias and an instance, where a declared property has no bit.

## Not built yet

- Handlers: a handler binding is refused with `emit.handler-binding`. Actions and callbacks
  are declarations only and emit nothing.
- Models and repeaters, keyed row diffing and move counts.
- `animate`, transitions and the clock.
- Reads and writes of opaque elements, and the element catalog beyond `Item`, `Rect`, `Toggle` and
  `Text`.
- Opaque elements in the element tree. They are refused with `emit.opaque-element`.
- `if`, `enter`, `exit`, `slot`, `preview`, `test` and `tr()`.
- A names section in the blob. Slots are addressed by index.

## Not decided

- Whether a `when` default belongs to the catalog. Until that is decided it is the zero
  value.
