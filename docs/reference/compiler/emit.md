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
   `emit.checker-errors`.
2. `buildTables`: maps each identifier and property to its owner, and each binding span to
   its binding.
3. `buildSlotTypes`: one `ValueType` per slot. A slot whose checker type has no runtime
   representation gives `emit.unsupported-type`.
4. `markWriters`: decides which binding writes each slot group. See "Writers" below.
5. `emitBindings`: lowers each binding to a stack program.
6. `checkLimits`: refuses output that exceeds the limits in the table below.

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
| `MAX_BLOB_BYTES` | 16 MiB |

Source nesting is bounded by the parser at 96, so `emit.stack-too-deep` cannot be reached
from source. The check stays so that the emitter fails safely if that bound changes.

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
| `emit.too-large` | A limit above was exceeded. |

## Judgment calls

- A `0` in a comparison or conditional takes the unit of the other side. The checker
  accepts it, and the emitter needs a unit to choose an instruction type.
- A `when` with no `else` uses the zero value of the target type as its default. The
  catalog defines no per-property defaults.
- An initializer is a derived binding, not a writable initial value. A host cannot write
  a property that has an initializer and no assignment. This follows the brief, which
  evaluates initializers at load.
- Models, `animate` and callback declarations emit nothing. Their slots, if any, remain
  present, and their values are not computed.
- Division by zero yields 0 at run time. Overflow saturates. Both are runtime rules, and
  the [VM reference](../runtime/vm.md) records them.

## Tests

- `tests/unit/compiler-emit-lowering-test.cc` checks exact instruction listings for each
  rule above, the error codes, and the superseded and duplicate writer cases.
- `tests/unit/compiler-emit-golden-test.cc` runs every `tests/data/nac/check/valid-*.nac`
  through parse, check, emit, blob, load and commit. The expected values are in
  `tests/data/nac/emit/*.values`. Four inputs whose bindings are not lowered yet are pinned
  to their emit error.
- `tests/unit/compiler-emit-property-test.cc` generates typed expressions, checks them
  against an independent oracle after load and commit, and checks that each binding's
  `load` operands equal its dependency groups.

## Not built yet

- Handlers: a handler binding is refused with `emit.handler-binding`. Actions and callbacks
  are declarations only and emit nothing.
- Models and repeaters, keyed row diffing and move counts.
- `animate`, transitions and the clock.
- Reads and writes of opaque elements, and the element catalog beyond `Item`, `Rect` and
  `Toggle`.
- `if`, `enter`, `exit`, `slot`, `preview`, `test` and `tr()`.
- A names section in the blob. Slots are addressed by index.

## Not decided

- Whether an initializer makes a property writable by the host. The current rule is in
  the judgment calls above.
- Whether a `when` default belongs to the catalog. Until that is decided it is the zero
  value.
