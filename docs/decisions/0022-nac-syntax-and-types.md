# 0022. `.nac` syntax and types

Status: Proposed, 2026-12-15. Draft from proposal §7.2, §7.4, §8, §21 and §24.3 and from spike S3 (`docs/spikes/s3-lang.md`). The owner accepts or changes it. Numbering: proposal Appendix C calls this topic 0008; this repository numbers it 0022 in writing order. [0008](0008-nac-bytecode-execution-path.md) is a different decision.

## Context

`.nac` describes a component's layout, state and bindings. It is compiled to one bytecode for development and release ([0008](0008-nac-bytecode-execution-path.md)). Proposal §8 sets the surface: QML-like syntax, strict typing, mandatory units, no JavaScript. The proposal's §8 says "sin cambios de fondo respecto a la v1", and the v1 text is not in the proposal file, so v1 alternatives cannot be cited.

The repository has no `.nac` code yet. `src/` holds only `base/` and `capi/`.

Spike S3 built a subset: lexer, parser, checker, bytecode compiler and blob format. Its grammar is written as EBNF in `docs/spikes/s3-lang.md`, section 5. The spike did not build `tr()`, previews, `test` blocks, the lossless CST, `if`, `enter`/`exit`, `slot` or generated headers (S3 §5 "Not in the subset", §9). The spike calls its grammar a starting point (ADR 0008, Context). S3 §10 asks for the AI benchmark of §21 before this syntax is accepted. The benchmark was designed and not run (S3 §8).

Alternatives: the proposal discusses one alternative for execution (compile bindings to C++, §2.1 and §9.2), which ADR 0008 rejects. It names no other syntax alternative.

## Decision

1. Shape. Declarations are `export component` and `export state`. Members are `property`, `callback`, `action`, `model`, `animate … with`, `when`, `for`, `id`, `name: expr` bindings, two-way `name <=> path` bindings, child elements and `import`. There is no JavaScript (§8).
2. Qualifiers. `in`, `out`, `inout` and `private` qualify properties (§8).
3. Types. `bool`, `string`, enums, `instant`, `date`, `duration` and `money` (§7.2, §7.4, §8). They map to `nacar::Instant`, `nacar::CivilDate`, `nacar::Duration` and `nacar::Money`. Enum values follow ADR 0001, decision 10.
4. Units are mandatory (§8, "tipado estricto y unidades obligatorias"). A numeric literal carries a unit. The unit set and the one exception are in Open.
5. Naming. Components and `state` declarations use PascalCase, as RULES.md requires for `.nac` components. Properties, callbacks, actions and enumerators use lowerCamelCase, as ADR 0001 decision 10 requires. The examples in §8 and §9.1 follow these rules.
6. Tooling (§8, §21). The lexer and parser are hand-written recursive descent with line and column in every error. The CST is lossless, with interning. An incremental query cache is shared with the language server. A checker runs, then an IR is built, and the IR becomes bytecode (ADR 0008). A generator writes the headers of `state` contracts (ADR 0023). Diagnostics carry stable codes (§21).
7. Starting grammar. The parser starts from the grammar of S3 §5. The proposal does not fix the final grammar. Each change is recorded in this folder, not only in code.

## Consequences

- One parser and one checker serve development and release, as ADR 0008 requires.
- The S3 subset parses and checks, but it has no run-time effect. `state` and `animate` parse and check only (S3 §5, §9).
- Mandatory units reject unitless literals at check time. App code writes ratios, such as opacity, through tokens that carry a type, as the §8 example does with `theme.opacity.disabled`.
- Parser and checker are fuzz targets (proposal §19.1). ADR 0008 keeps the fuzz target in CI as a condition.

## Open

- The AI benchmark (§21: at least 80 % of tasks compile on the first try in F0). It was designed in S3 §8 and not run. S3 §10 asks for it before this syntax is accepted.
- Unit set. The proposal names no unit list. The spike accepts `dp`, `ms` and `s`, and stores `s` as `ms` (S3 §5, §11.3). Ratios such as opacity have no unit in the spike.
- The literal `0`. The spike accepts it without a unit and rejects every other unitless number (S3 §11.2). The §8 example uses `inset: 0`, but §8 also says units are mandatory. The owner decides whether `0` is the only exception.
- Numeric types. The proposal names no `int` or real type for `.nac`.
- Comments. The spike grammar has `//` comments (S3 §5). The proposal does not state a comment syntax. `nacar.toml` can forbid comments in an app (§24.3, `comments = "forbid"`).
- Grammar not yet built: `if`, `enter`/`exit`, `slot`, `preview`, `test`, `tr()`, `nacar migrate`.
- Binding direction. §8 names `in`, `out`, `inout` and `private`, and S3 parses them. The proposal writes no rule for direction.
- Reserved words. The S3 list (S3 §5 notes) is the spike's. The proposal does not list them.
- Numbering. Appendix C of the proposal uses 0008 for this topic, and this repository already uses 0008 for the execution path. The numbers must be reconciled before acceptance.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §2.1, §7.2, §7.4, §8, §19.1, §21, §24.3, Appendix C.
- Spike S3 report: `docs/spikes/s3-lang.md`, sections 4, 5, 7, 8, 9, 10, 11.
- ADR [0001](0001-clang-tidy-baseline.md), decision 10 (enumerators); ADR [0008](0008-nac-bytecode-execution-path.md).
- `RULES.md`, section Naming.
