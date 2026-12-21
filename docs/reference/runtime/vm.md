# Bytecode VM

The VM (`src/runtime/vm/`, layer 5) runs the programs that [emit.md](../compiler/emit.md)
produces. It is the runtime half of the bytecode path of
[ADR 0008](../../decisions/0008-nac-bytecode-execution-path.md). It sits on the reactive
graph in [reactive.md](reactive.md), which decides which bindings run. The VM decides what
they compute.

The pieces, in the order a blob is loaded:

| Module | Role |
|---|---|
| `blob.hxx`, `blob.cc` | Encodes and decodes the `S3BC` blob. |
| `verifier.hxx`, `verifier.cc` | Checks a decoded program and builds the reactive graph. |
| `interpreter.hxx`, `interpreter.cc` | Runs one binding. It implements `reactive::Evaluator`. |
| `slot-store.hxx` | Holds the current value of every slot. |
| `machine.hxx`, `machine.cc` | Owns the graph, the interpreter and the store. The host API. |
| `loader.hxx`, `loader.cc` | `loadBlob(bytes)`: decode, verify, build, start. |

## Blob format, version 4

All integers are little-endian. The blob has a 16-byte header, a table of seven sections, and
the seven section payloads in the same order.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | Magic `S3BC` |
| 4 | 2 | Version, `4` |
| 6 | 2 | Section count, `7` |
| 8 | 4 | Total size, which must equal the input size |
| 12 | 4 | Reserved. Written as zero, ignored on read |

Each section table entry is 12 bytes: kind (`u32`, 1 to 7 in order), offset and size.

| Kind | Section | Entry size | Entry |
|---|---|---|---|
| 1 | Slots | 8 | type (`u8`), 3 reserved, group (`u32`) |
| 2 | Constants | 16 | type (`u8`), 3 reserved, length (`u32`), payload (`u64`) |
| 3 | Strings | 1 | Raw bytes. A string constant points here with its payload offset. |
| 4 | Code | 8 | opcode (`u8`), type (`u8`), 2 reserved, operand (`u32`) |
| 5 | Bindings | 20 | target, code begin, code count, dependency begin, dependency count |
| 6 | Dependencies | 4 | slot (`u32`) |
| 7 | Elements | 16 | kind (`u8`, `0` for a component, otherwise catalog index plus 1), role (`u8`, `0` visual, `1` state), 2 reserved, parent (`u32`, `NO_PARENT` for a root), first slot (`u32`), explicit mask (`u32`) |

Value types: boolean 1, string 2, length 3, duration 4, colour 5. A boolean constant is `0` or `1`. A colour constant is `0` to `0xFFFFFFFF`, packed as `R<<24 | G<<16 | B<<8 | A`.
The explicit mask holds bit `i` for local property `i` of the element. Bit `i` is set when
the program writes that property: a binding that lowers to its slot, or either side of a two-way
alias (see [ADR 0039](../../decisions/0039-element-geometry.md)). A catalog element has a bit
for each of its catalog properties. A non-state component has bits for its five `Item` properties only, and a state component has none
(`x`, `y`, `width`, `height` and `inset`), because its declared properties are not geometry.
Reserved bytes are zero on write and ignored on read. Jump operands are absolute: the target
instruction index times 8.

Decoding rejects, in this order: a blob above `MAX_BLOB_BYTES`, a blob shorter than its
header, a wrong magic, a wrong version (versions 2 and 3 are rejected), a section table that is not the
expected one, a total size that differs from the input, a section that runs past the end
(`vm.truncated-section`), a section size that is not a multiple of its entry size, any
count above its `MAX_*` limit, an element whose reserved bytes are not zero or whose kind byte is
out of range (`vm.bad-element-kind`), an element role other than visual or state
(`vm.bad-element-role`), and an explicit mask with a bit beyond its element's properties
(`vm.bad-element-mask`). Decoding does not check the meaning of the code. That is the
verifier's job.

`blob.cc` asserts at compile time that the section table and the entries at their limits fit in `MAX_BLOB_BYTES`, so the encoder stays within that size for any program within the count limits. Version 3 needed 17 MiB for that: at `MAX_ELEMENTS` the elements alone take 4 more bytes each than in version 2, which put the total 100 bytes past 16 MiB. Version 4 keeps the 16-byte element entry and only gives one of its reserved bytes the role, so the total is unchanged and the limit stays 17 MiB. No count limit changed (see [ADR 0039](../../decisions/0039-element-geometry.md)).

## Instructions

Each instruction has a type. The stack effect is shown with the top on the right.

| Opcode | Stack effect | Operand and types |
|---|---|---|
| `pushConstant` | `( -- v )` | Constant index. The constant type must equal the instruction type. |
| `load` | `( -- v )` | Representative slot. The slot type must equal the instruction type. |
| `add`, `subtract`, `multiply`, `divide` | `( a b -- r )` | Length or duration. |
| `negate` | `( a -- r )` | Length or duration. |
| `equal`, `notEqual` | `( a b -- bool )` | Boolean, string, length or duration. |
| `less`, `lessEqual`, `greater`, `greaterEqual` | `( a b -- bool )` | Length or duration. |
| `logicalNot` | `( a -- bool )` | Boolean. |
| `logicalAnd`, `logicalOr` | `( a b -- bool )` | Boolean. |
| `concatenate` | `( a b -- s )` | String. |
| `jump` | `( -- )` | Forward target. |
| `jumpIfFalse` | `( c -- )` | Forward target. Pops a boolean. |

## Verifier

`verifyProgram` accepts a decoded program only if every rule below holds. Each rule has its
own code in `vm_errors`.

| Rule | Code |
|---|---|
| Every count is within its `MAX_*` limit | `vm.too-many-*` |
| A slot type tag is valid, and its group is a representative of the same type | `vm.bad-type-tag`, `vm.bad-index`, `vm.type-mismatch` |
| A constant type tag is valid, and a boolean constant is `0` or `1` | `vm.bad-constant` |
| A binding target is a representative. Its code and dependency ranges are in bounds, and every dependency is a slot | `vm.bad-index` |
| Each group has at most one writer | `vm.duplicate-writer` |
| An instruction's opcode and type tags are valid | `vm.bad-opcode`, `vm.bad-type-tag` |
| A constant or slot operand is in range, and the operand type matches the instruction | `vm.bad-index`, `vm.type-mismatch` |
| A jump operand is a multiple of 8, and its target is after the jump and at most the binding's end | `vm.bad-jump` |
| Every instruction is reached by some path | `vm.bad-jump` |
| The operand stack never goes below zero, and never above `MAX_STACK_DEPTH` | `vm.stack-underflow`, `vm.stack-overflow` |
| Paths that reach one jump target agree on the stack's shape and types | `vm.stack-residue`, `vm.type-mismatch` |
| At the end, the stack holds one value of the target's type | `vm.stack-residue`, `vm.type-mismatch` |
| The dependency edges have no cycle, including a binding that reads its own slot | `vm.binding-cycle` |
| The element table is a pre-order forest: element 0 starts at slot 0, first slots never decrease and stay within the slots, each parent is an earlier element on the chain of ancestors, and a root is a component | `vm.bad-element-tree`, `vm.bad-element-slots` |
| A catalog element's kind is in the catalog, its slot range holds exactly the catalog's properties, and each slot type is the catalog's type for that property | `vm.bad-element-kind`, `vm.bad-element-slots`, `vm.type-mismatch` |
| A colour constant is in `0` to `0xFFFFFFFF` | `vm.bad-constant` |
| An element's explicit mask has no bit beyond its properties (a component: its five `Item` properties; a state: none) | `vm.bad-element-mask` |
| A state element has no catalog kind and no children, and its parent is never a state | `vm.bad-element-role` |

The stack check is a forward pass per binding. It needs no fixed point, because a jump may
only go forward. The cycle check reuses `reactive::GraphBuilder::freeze`. A cycle surfaces as
`runtime.cycle` there and is reported here as `vm.binding-cycle`.
`freeze` has two other failures, an unknown cell and an edge into a source. The verifier cannot
reach either one. Every edge ends at the derived cell of a binding, and every edge starts at a
cell the verifier assigned to a slot, so a failed freeze can only be a cycle.

Verification also builds the reactive graph. Each representative slot without a writer
becomes a source. Each binding becomes a derived cell, and each dependency becomes an edge.
The result is `VerifiedGraph`, which holds the frozen graph and the cell of every slot.

## Values and arithmetic

- Lengths and durations are `int64`. Lengths are micro-dp. Durations are milliseconds.
- `add`, `subtract`, `multiply` and `negate` saturate at the bounds of `int64`.
- `divide` truncates toward zero. Division by zero yields `0`. `MIN / -1` saturates.
- `logicalAnd` and `logicalOr` evaluate both operands. Neither short-circuits.
- Strings compare and concatenate by bytes.
- Booleans are `0` or `1` in the store.
- Colours are `uint32` values packed as `R<<24 | G<<16 | B<<8 | A`. Equality compares them as numbers, and `number()` refuses them.

The emitter stores zero-valued bindings and `when` defaults as zero of the target type, so
a binding always produces one value.

## Machine

`Machine` is non-movable. It owns the program, the slot store, the interpreter and the
graph. A host works with slots by index.

- `start()` observes every cell, then evaluates every derived binding once, in position
  order. Positions are a valid evaluation order, so every derived value is consistent before
  the first commit. `loadBlob` calls `start()`.
- Construction applies the catalog default of each writable group representative: the `defaultNumber` or `defaultText` of its catalog property, written through the setters a host uses. A group has one representative, which the emitter chooses (for an alias, the right-hand side; see the emit reference), so a group has one default and the other members have none of their own. A host write replaces it. Derived slots get no default.
- `begin()` opens a transaction. The typed setters `writeLength`, `writeDuration`,
  `writeBool`, `writeString` and `writeColor` write a source. Each checks the slot index, the slot type
  and that the slot is a source, then writes through the graph. A failed call changes
  nothing.
- A derived slot refuses host writes with `vm.not-a-source`. An initializer is a derived
  binding, so its property is not host-writable. ADR 0008 fixes the dependencies at compile
  time, and a host write to a derived cell would break that graph. The refusal is tested
  by the initializer case in `compiler-emit-golden-test.cc` and by the derived-slot case in
  `runtime-vm-machine-test.cc`.
- A write changes the stored source value at once. Derived values change only at `commit()`.
  A read between `begin()` and `commit()` of a derived slot shows the value from before the
  transaction.
- `commit()` settles the graph and returns the slots that changed, as representatives.
  An alias reports through its representative. A written source is reported even when the
  new value equals the old one. A derived slot is reported only when its value changes.
- `number(slot)` reads a length, duration or boolean (as `0` or `1`). `text(slot)` reads a
  string, and `color(slot)` reads a colour. Each refuses the other kinds with `vm.type-mismatch`.

Errors from the machine: `vm.unknown-slot`, `vm.type-mismatch`, `vm.not-a-source`, and the
reactive errors `runtime.no-transaction` and `runtime.transaction-open`.

## Memory

`Machine::liveBytes()` counts the frozen graph, the graph's bit sets and work lists, the
slot store, and the machine's own tables. `Machine::cellCount()` counts the cells, so live
bytes per node is their ratio. The stack of the interpreter is reserved at `MAX_STACK_DEPTH`
when the machine is built, and string temporaries reuse their capacity.

After warm-up, a frame of numeric source writes and commits allocates nothing. The test is
`tests/alloc/runtime-vm-alloc-test.cc`: 1000 frames over a 64-derived-binding program, with a
control case that shows the counter does see allocations.

## Tests

- `tests/unit/runtime-vm-blob-test.cc`: round trip, header, bad magic, version (versions 2 and 3 are
  rejected) and trailing bytes, the explicit mask of each element (16-byte entries, the catalog and
  component bounds), the role byte of each element (stored in byte 1 and round-tripped, and a role
  other than visual or state rejected), a truncated section, a bad section size, and every count
  limit at its accepted and rejected side. It also checks `MAX_BLOB_BYTES`.
- `tests/unit/runtime-vm-verifier-test.cc`: one case per verifier rule, including a flipped
  index in a blob, a misaligned, backward and out-of-range jump, an unreachable instruction,
  stack underflow, stack overflow at `MAX_STACK_DEPTH` (accepted) and one above (rejected),
  a type mismatch, a cycle, a self cycle and a duplicate writer. Each count limit is tested
  at both sides.
- `tests/unit/runtime-vm-machine-test.cc`: saturating arithmetic, division by zero, ordering,
  string operations, load-time evaluation order, commit propagation, the typed setters'
  errors, transaction guards, aliases, conditionals and a rejected blob.
- `tests/unit/runtime-vm-element-property-test.cc`: random element forests, valid and mutated, checked against an independent path oracle. The verifier must accept exactly the valid ones, and each valid one must survive a blob round trip.
- `tests/unit/compiler-emit-golden-test.cc` and `compiler-emit-property-test.cc` run emitted
  programs through this module. See [emit.md](../compiler/emit.md).
- `tests/fuzz/compiler-emit-blob-fuzz.cc` and `compiler-emit-run-fuzz.cc` each run for 300 seconds
  under the fuzz preset (`ctest --test-dir build/fuzz -R compiler-emit`). The blob target seeds
  from `tests/fuzz/corpus/compiler-emit-blob/`; the run target seeds from
  `tests/fuzz/corpus/compiler-emit-run/`.

## Measurements

The benchmark is `tests/unit/runtime-vm-bench-test.cc`, tagged `[.bench]`. It runs a
1000-binding program over 100 sources in a release build, with medians over five runs.

Release build, `nacar-test-runtime-vm "[.bench]"`, two runs on one 16-core machine. Each reported
value is the median of five runs of 2,000 frames. The machine was not quiet: the load average was
10.7 to 13.8 from other builds during both runs (`uptime` before and after each run).

| Case | Run 1 | Run 2 |
| --- | --- | --- |
| Every source changes, median ns per frame (1,000 bindings) | 39,662 | 43,078 |
| One source changes, median ns per frame | 5,182 | 5,575 |
| Live bytes per node (live bytes divided by cell count) | 186.1 | 186.1 |

The target is under 0.1 ms (100,000 ns) per frame. The slowest run is about 2.3 times under it.

## Not built yet

- Host-visible values for `instant`, `date` and `money`, and lists. The emitter refuses them
  with `emit.unsupported-type`.
- Calls, string ordering and the other operators that are not in the instruction table.
- A names section in the blob. Slots are addressed by index.
- A digest or signature on the blob. Integrity beyond verification is not checked.
- Lazy evaluation. The machine observes every cell, so every dirty derived value is computed
  at commit, not when a host reads it.
- Actions, handlers, animation, repeaters and opaque elements.
- The C ABI. The VM is internal until the host API is designed.

## Not decided

- The runtime policies for division by zero (yields `0`) and for overflow (saturates). The
  alternative is an error value, which would change the instruction semantics.
- Whether observation should be lazy once reads are part of the host API. That changes when
  derived values are computed, not what they are.
