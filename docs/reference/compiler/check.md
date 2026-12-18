# Check: names, types, units and the semantic model

The checker is the second stage of the `.nac` compiler, after the [syntax stage](syntax.md). The module is `nacar::compiler-check`, with sources in `src/compiler/check/`. Its headers are private: tests include them as `"compiler/check/..."`. It depends only on `nacar::compiler-syntax` and `nacar::base-error`, and it is layer L7.

Entry point: `nacar::check::check(const syntax::ParseOutput&) -> Result<CheckOutput>`. Bad `.nac` code does not fail the call. The checker reports diagnostics and keeps going. A tree with parse errors is checked too: error nodes and missing pieces are skipped without a second report. Only the limits in [Limits](#limits) fail the call, with a `check.too-many-*` error.

The rules come from the nacar proposal (v2, C++ edition: sections 7.2, 7.4, 8, 9.1 to 9.3, 21 and Appendix C), from ADR 0022, ADR 0023 and ADR 0024, and from [spike S3](../../spikes/s3-lang.md), sections 5 and 11. The checker walks the lossless syntax tree. It does not copy the spike's AST.

## The model

`CheckOutput` holds a `SemanticModel` and the diagnostics. The model is flat tables with integer ids. It holds no pointers into the tree and no `shared_ptr`. Every entry records the byte span of its node, so names are spans into the source, not copies. The structs are in `check.hxx`.

| Table | Entry type | Holds |
| --- | --- | --- |
| `imports` | `Span` | the name of each import |
| `components` | `ComponentInfo` | each `component` and `state` declaration: name, span, exported flag, kind |
| `properties` | `PropertyInfo` | each declared property: name, span, owner, qualifier, type |
| `callables` | `CallableInfo` | each callback or action: name, span, action flag |
| `parameters` | `ParameterInfo` | each callback parameter: name, span, type |
| `models` | `ModelInfo` | each `model` declaration, by name only; the row type and key are not resolved |
| `elements` | `ElementInfo` | each element instance, including each component's root (`root` flag): type name, id span, type, owner |
| `bindings` | `BindingInfo` | each assignment, initializer or handler: kind, span, target, dependency range |
| `dependencyList` | `Dependency` | the dependency sets of all bindings, concatenated; `OPAQUE_PROPERTY` marks an unchecked read |
| `aliases` | `AliasInfo` | each two-way binding `a <=> path` |
| `storage` | `std::uint32_t` per slot | the representative slot of the storage group of each slot |

Slots. Each element owns a contiguous run of slots, one per property it has. A property is addressed by its element and its local index. For a catalog element, the local index is its position in the catalog. For a component element that is not a state, the first five locals are the `Item` properties (`x`, `y`, `width`, `height`, `inset`), then the declared properties in declaration order. A state has no `Item` properties. The slot of `(element, local)` is `firstSlot + local`.

`SemanticModel::dependenciesOf(binding)` returns the dependency set of a binding as a `std::span`. `SemanticModel::storageOf(element, property)` returns the representative slot of a property.

## Scope order

A name in a binding, a condition, an animation, a call or the right side of `<=>` resolves in this order. `E` is the element that holds the expression, and `C` is the component that declares it:

1. An `id` of `C`. The root element has the implicit id `root`. A state has no ids, so `root` is unknown inside a state.
2. If `E` is opaque (its type is imported), the name is an unchecked read recorded as `OPAQUE_PROPERTY`, and resolution stops.
3. A property of `E`. For a catalog element, its catalog properties. For a component instance that is not a state, the `Item` properties and the declared properties of that component.
4. A property of the root of `C`: the `Item` properties and the declared properties.
5. A name declared in the file. An import is an unchecked value. A component of the file is not a value: `check.not-a-value`.
6. Otherwise `check.unknown-name`.

Each shadowing case has a golden input under `tests/data/nac/check/`:

- An id shadows a property of the same name: `invalid-scope-id-shadows-property` (`check.not-a-value`).
- An element's own property is read before the root's: `invalid-scope-self-cycle` reports the cycle `Rect.radius -> Rect.radius`, so the read resolved to the element.
- A root property beats an imported name: `valid-scope-property-over-import`.
- A root property is visible from a child element: `valid-scope-root-property`.
- A component name used as a value: `invalid-scope-component-value`.
- `root` inside a state is unknown: `invalid-state-root-name`.

A name followed by `.member` resolves its head as above, then:

- on an element, the member must be one of its properties, otherwise `check.unknown-property`;
- on a property, a further member is `check.unknown-property`;
- on an imported element, the rest is unchecked.

A call names a callback of `C`, as `f(args)` or `root.f(args)`. An action cannot be called from an expression. Calling anything else is `check.not-callable`. The argument count must match the callback (`check.argument-count`), and each argument must be assignable to its parameter (`check.type-mismatch`).

## Bodies

- Property, callback, action and model declarations are allowed only at the top level of a body. Anywhere else they are `check.misplaced-member`.
- Actions are allowed only in a state. A callback is not allowed in a state.
- A state body allows `property`, `action` and `model`, and nothing else. Any other member is `check.misplaced-member`.
- In a component body, any other member is allowed, except a `for` block. A `for` block is `check.unsupported-construct`, and its body is not checked.
- A `when` condition must be `bool` (or unknown), otherwise `check.type-mismatch`. The reads of the condition are added to the dependency set of every binding inside the block.
- An `animate` member names a property of its element (`check.unknown-property`, unless the element is opaque) and takes a duration expression (`check.type-mismatch` otherwise). It does not create a binding and has no dependency set.

## Qualifiers and access

Qualifiers are `in`, `out`, `inout`, `private`, or none. The rules below are about the element that owns the property, not about where the expression is written.

- Reading a property of a non-root element that has no qualifier, or is `private`, is `check.not-accessible`. Other qualifiers are readable.
- Writing a property of a non-root element that has no qualifier, or is `private`, is `check.not-accessible`.
- Writing an `out` property of a non-root element is `check.write-out-property`. `in` and `inout` are writable.
- Writing an `in` property of the root is `check.write-in-property`. Other root properties are writable.
- The root's properties and the built-in properties are always readable.
- Initializers (the default value of a declared property) are exempt from the write rules and do not count as binds. They still produce a binding and a dependency set.

## Types

| Type | Where it comes from | Notes |
| --- | --- | --- |
| `bool` | `true`, `false`, the name `bool` | |
| `string` | string literals, the name `string` | `+` concatenates two strings |
| `length` | a number with unit `dp`, the name `length` | stored as micro-dp |
| `duration` | a number with unit `ms` or `s`, the name `duration` | `s` is stored as milliseconds |
| `color` | `#` and 3, 4, 6 or 8 hex digits, the name `color` | packed `0xRRGGBBAA`, see Colour literals |
| `zero` | the literal `0` only | assignable to `length` and `duration` only |
| `instant`, `date`, `money` | declared property types only | no literals |
| component | a component of the file, as a type name | see `check.unknown-type` |
| import | a name imported from another module | opaque: unchecked |

Assignability: an unknown type is assignable both ways. `zero` is assignable to `length` and `duration`. Any other type is assignable only to itself.

Declared enums are not implemented. The parser has no enum declaration, so an enum name used as a type is `check.unknown-type`. Ratio types are not checked. The spike's `opacity` property is not in the catalog, because the proposal gives it no type. `color` is a checked type: `Rect` and `Text` have a `color` property of that type.

### Colour literals

A colour literal is `#` followed by identifier characters. The checker reads the text after `#`, which must be 3, 4, 6 or 8 hexadecimal digits in either case. A 3- or 4-digit form repeats each digit. A 6-digit form has alpha `FF`. The value is packed as `R<<24 | G<<16 | B<<8 | A`. A character that is not a hex digit gives `check.color-not-hex`. Any other digit count gives `check.color-digit-count`. Both are reported on the literal. The classification is `classifyColor` in `src/compiler/check/color-literal.cc`. The element catalog is in `src/runtime/catalog`, a leaf module that the checker and the emitter both read.

## Units

Units are mandatory, as ADR 0022 Decision 4 requires. The owner decided the unit set and the one exception on 2026-12-15.

- The units are `dp`, `ms` and `s`. `s` is stored as milliseconds.
- A bare `0` is the only unitless number. The rule is one named constant, `UNITLESS_ZERO` in `number-literal.hxx`. Any other unitless number is `check.missing-unit`.
- A `dp` literal has at most six decimal places (micro-dp). An `ms` literal is a whole number. An `s` literal has at most three decimal places, which is whole milliseconds. So `1.5ms` is `check.number-not-representable`, and so is `1.0005s`. A value that overflows 64 bits is the same error.
- An unknown suffix, such as `10px`, is `check.unknown-unit`.

## Expressions

An operator that reports an error yields the unknown type. The binding that uses it then reports nothing further, so one mistake gives one diagnostic.

| Operator | Operands | Result | Error |
| --- | --- | --- | --- |
| `!` | `bool` | `bool` | `check.type-mismatch` |
| unary `-` | length, duration or zero | the same type | `check.type-mismatch` |
| `&&`, `\|\|` | `bool` | `bool` | `check.type-mismatch` |
| `==`, `!=` | two values of one type, or a length or duration and zero | `bool` | `check.mixed-units` for a length and a duration; otherwise `check.type-mismatch` |
| `<`, `<=`, `>`, `>=` | length or duration of one kind, or zero | `bool` | `check.mixed-units` for a length and a duration; otherwise `check.type-mismatch` |
| `+` | two strings give `string`; otherwise the additive rules | see below | |
| `-` | the additive rules; strings are not allowed | see below | |
| additive rules | zero and zero give zero; a unit and the same unit, or zero, give that unit; zero and a unit give the unit | the unit or `zero` | `check.mixed-units` for a length and a duration; otherwise `check.type-mismatch` |
| `*` | a unit and zero (either order) give the unit; zero and zero give zero | the unit or `zero` | a unit and a unit: `check.type-mismatch`, or `check.mixed-units` if the kinds differ |
| `/` | a unit divided by zero gives the unit; zero divided by zero gives zero | the unit or `zero` | zero divided by a unit, a unit divided by a unit: `check.type-mismatch`, or `check.mixed-units` if the kinds differ |
| `?:` | the condition is `bool`; both branches have one type, or one is zero and the other a unit | the branch type | the condition is `check.type-mismatch`; branches that do not fit are `check.type-mismatch` on the whole expression |

Because `/` between two lengths is a `check.type-mismatch`, a ratio of two lengths is not expressible yet. See [Not decided](#not-decided).

## Bindings and aliases

- An assignment `name: expr` binds a property of its element. An initializer binds a declared property with its default value. A handler `onX: call` binds the signal `x`.
- A catalog element has these signals: `Toggle` has `toggled`. A component instance has its callbacks as signals. An unknown signal is `check.unknown-signal`.
- A handler's expression must be a call to a callback, otherwise `check.not-callable`.
- A property or signal bound a second time in one element is `check.duplicate-binding`. Initializers do not count. A second handler for a signal that is already handled is also a duplicate.
- A two-way binding `a <=> path` makes the storage of `a` and `path` one storage group. The representative is the smallest slot. The two sides must have the same type, otherwise `check.two-way-type-mismatch`. Both sides must be writable, and `path` must be a value.
- An alias with an opaque side is not joined to storage, since its target is unchecked.
- A storage group is bound once. An assignment or a two-way binding counts as a bind of its target. A second bind to any slot of the same group is `check.duplicate-binding`.

## Dependency sets

For a binding `b` in element `E` with expression `X`, the dependency set is the set of `(element, local property)` pairs read by `X`, together with the reads of every `when` condition that encloses `b`. Each set is sorted by element and then by local property, and has no duplicates. A read of an opaque element is recorded with the local property `OPAQUE_PROPERTY`.

Handlers are bindings too, with kind `handler`, so their reads are recorded. They produce no edges in the cycle graph.

The tests check the sets in two ways. The golden dumps list every set for each valid input, and a seeded property test recomputes each set from the source text and compares. The same test checks each cycle verdict against an independent cycle check.

## Geometry reads

An element's geometry is explicit when a binding in the source writes it, or when it is one side of a two-way binding. The writing binding is an assignment or an initializer, and both sides of `<=>` count as written. Only the five `Item` properties (`x`, `y`, `width`, `height` and `inset`) have this rule, because they are the locals `0` to `4` of every element. Declared properties are not geometry. A component instance's `Item` property is also explicit when its component's root binds it, because the declaration reaches every instance, so an instance's geometry can be read after the declaration sets it. A state has no geometry, so a read of one of its locals is not checked.

A binding that reads one of these properties of an element where it is not explicit gets `check.unset-geometry-read` at the binding's span. The detail names each unset read, as `element.property`, in dependency order. One binding gets one diagnostic. The reason is in [ADR 0039](../../decisions/0039-element-geometry.md): an unset geometry property has a layout result, not a value, and reading a layout result is not designed. The spec's Switch example reads `track.height` and `track.width`, so it has this diagnostic (the golden input `proposal-switch.nac`).

The rule runs after the duplicate and alias passes, so it sees every writer in the file, whatever its order.

## Cycles

A binding cycle is a path of storage groups where each assignment or initializer reads the next group, and the last reads the first. Two-way aliases join storage groups, so a cycle through an alias is found too.

The checker runs a depth-first search over the graph and reports each back edge once, at the binding that closes it, with the path as the detail. For example, `invalid-binding-cycle` reports `check.binding-cycle` at `height: width`. The detail is the path of labels, such as `Rect.width -> Rect.height -> Rect.width`. A label is the element's id, the component name for a root, or the type name. At most 100 cycles are reported, the same cap as the diagnostics.

## Diagnostics

Each diagnostic has its code, its byte span, a `LineColumn` and a detail string where a detail helps. The list is sorted by byte position (stable for equal positions) and capped at `MAX_CHECK_DIAGNOSTICS`, which is 100, the same cap as the parser. Limit errors are not diagnostics: they fail the call.

Codes, with their messages as defined in `check-errors.hxx`:

| Code | Message |
| --- | --- |
| `check.unknown-name` | Name is not an id, a property or an imported component in this scope |
| `check.unknown-property` | Element or value has no property with this name |
| `check.unknown-element-type` | Element type is not a built-in element, a component of this file or an import. A `state` is not an element type, so a state instance cannot be written. |
| `check.unknown-type` | Type name is not a built-in type, a component of this file or an import |
| `check.color-not-hex` | A colour literal has a character after the # that is not a hexadecimal digit |
| `check.color-digit-count` | A colour literal needs 3, 4, 6 or 8 hexadecimal digits after the # |
| `check.unknown-signal` | Handler names no signal of this element |
| `check.unknown-unit` | Number unit is not dp, ms or s |
| `check.missing-unit` | Number has no unit; only a bare 0 may omit it |
| `check.number-not-representable` | Number overflows or has more digits than its unit holds |
| `check.duplicate-declaration` | Name is already declared in this scope |
| `check.duplicate-id` | Id is already used in this component |
| `check.duplicate-binding` | Property or signal is bound more than once |
| `check.type-mismatch` | Value or operand has a type that does not fit here |
| `check.mixed-units` | Length and duration cannot be combined |
| `check.argument-count` | Call passes a different number of arguments than the callback declares |
| `check.write-out-property` | An out property is written from outside its component |
| `check.write-in-property` | An in property is written from inside its component |
| `check.not-accessible` | A private property or a property without a qualifier is used from outside its component |
| `check.not-a-value` | Element or component name is not a value |
| `check.not-callable` | Only a callback call may be a handler, and only a callback of this component may be called |
| `check.misplaced-member` | Member is not allowed in this body |
| `check.unsupported-construct` | Construct is parsed but not checked yet |
| `check.binding-cycle` | Binding reads a property that depends on this binding |
| `check.two-way-type-mismatch` | Both sides of a two-way binding must have the same type |
| `check.too-many-components` | File declares more components than the checker limit |
| `check.too-many-elements` | File has more elements than the checker limit |
| `check.too-many-slots` | Element properties exceed the checker limit |
| `check.too-many-bindings` | File has more bindings than the checker limit |
| `check.unset-geometry-read` | Binding reads x, y, width, height or inset of an element that the program does not set |
| `check.too-many-dependencies` | Dependency sets exceed the checker limit |

The golden inputs under `tests/data/nac/check/` pin the position and detail of the diagnostics for each group of codes.

## Limits

Each limit is a named constant in `check.hxx`. Reaching the limit exactly is allowed. One more fails the call with the matching error. The unit tests check both sides of each limit.

| Constant | Value | Error |
| --- | --- | --- |
| `MAX_CHECK_COMPONENTS` | 1024 | `check.too-many-components` |
| `MAX_CHECK_ELEMENTS` | 16384 | `check.too-many-elements` |
| `MAX_CHECK_SLOTS` | 2^20 | `check.too-many-slots` |
| `MAX_CHECK_BINDINGS` | 65536 | `check.too-many-bindings` |
| `MAX_CHECK_DEPENDENCIES` | 2^20 | `check.too-many-dependencies` |
| `MAX_CHECK_DIAGNOSTICS` | 100 | the list is truncated, not failed |

The recursion over expressions and bodies is bounded by the parser's nesting limit, `MAX_NESTING_DEPTH` (96).

## Not checked yet

- `for` blocks (`check.unsupported-construct`; the body is skipped).
- Syntax that the parser does not build yet: `if`, `enter` and `exit`, `slot`, `preview`, `test`, `tr()` and `nacar migrate`.
- Theme tokens (`theme.*`). They are not in scope, so they are unknown names.
- Colour and ratio types.
- Model row types and keys.
- The contents of imported modules. Their names are unchecked values or elements.
- Declared enums.

## Not decided

The owner decided the unit set (`dp`, `ms`, `s`) and the bare `0` on 2026-12-15, as ADR 0022 Decision 4 and its Open items record. Both are implemented, so they are not listed here.

Open items of [ADR 0022](../../decisions/0022-nac-syntax-and-types.md), not decided:

- The AI benchmark (proposal section 21: at least 80 % of tasks compile on the first try). It was designed in spike S3 section 8 and has not been run.
- Numeric types. The proposal names no `int` or real type for `.nac`.
- Comments. The spike grammar has `//` comments, and the proposal states no comment syntax.
- Grammar not yet built: `if`, `enter` and `exit`, `slot`, `preview`, `test`, `tr()` and `nacar migrate`.
- Binding direction. The proposal writes no rule for `in`, `out`, `inout` and `private` beyond the access rules above.
- Reserved words. The spike's list is the only one; the proposal does not list them.
- Numbering. Appendix C of the proposal and this repository both use number 0008, for different records.

Open items of [ADR 0023](../../decisions/0023-state-contract-and-actions.md), not decided. The checker treats action parameters as plain parameters, so their direction is not checked:

- Failure reporting: whether actions need a general error property.
- Setter behaviour: whether a generated setter notifies bindings at once, checks the thread, or may run off the UI thread.
- Parameter direction for actions (`in`, `out`, `inout`).
- Key uniqueness. Spike S3 section 11.7 names it as a precondition that the runtime does not check.
- Concurrent actions: whether a second call waits, cancels or runs in parallel.
- `mock()`: the proposal says it exists and does not describe it.
- Rust contracts, scheduled for 1.x (proposal section 28, decision 8).

Open items of [ADR 0024](../../decisions/0024-reactivity-and-memory.md), not decided. The checker produces the dependency sets that the reactive graph needs, and nothing more:

- Pull-lazy reads and level order: how a read outside a frame evaluates a dirty binding.
- The transaction boundary.
- Arena size, handle width and generation width.
- Capacity: the budget per node (116 bytes against a 96-byte budget).
- Image and atlas budgets.
- The change format: range diffs against move counts.
- Measurements of allocations per frame and of per-node cost in an arena.
