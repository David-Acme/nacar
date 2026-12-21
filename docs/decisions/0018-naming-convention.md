# 0018. Naming convention, UPPER_SNAKE constants, lowerCamelCase enumerators and the Windows macro safeguards

Status: Accepted, 2026-12-15 (owner).

## Context

The proposal sets the naming rules in §4.1 C12 and in §4.3. Two items of the
owner's list in §28 are the naming decisions: item 2 makes constants UPPER_SNAKE,
with the Windows safeguards of §3.3 point 4, and item 10 makes enumerators
lowerCamelCase, so that `Status::listening` has the same name in C++ and in
`.nac`. This record covers Appendix C 0005.

§3.3 point 4 gives the reason for the safeguards. `<windows.h>` defines macros
such as `ERROR`, `DELETE`, `IN`, `OUT`, `OPTIONAL`, `NEAR`, `FAR`, `min` and `max`.
Macros ignore namespaces. Argus used two constant styles, `UPPER_SNAKE` and
`kName`. The proposal asks for one style, and for a gate that rejects names that
collide with known system macros.

The rule set is in the table in `RULES.md` (section Naming). The check is
`readability-identifier-naming` in `.clang-tidy` (ADR 0001).

## Decision

- Types, structs, classes and enums are PascalCase.
- Functions, variables and parameters are lowerCamelCase.
- Enumerators are lowerCamelCase.
- Private members are lowerCamelCase with a trailing `_`.
- Constants and `constexpr` variables are UPPER_SNAKE.
- Namespaces are lower_case, and source files are kebab-case with `.hxx` or `.cc`.
- A name that a supported platform defines as a macro is not used. The list is
  `PLATFORM_MACRO_NAMES` in `tools/gates/banned-gate.cc`. `min` and `max` are
  allowed only with a scope qualifier, as in `std::max`.
- On Windows, every nacar target is built with `WIN32_LEAN_AND_MEAN`, `NOMINMAX`,
  `UNICODE` and `_UNICODE`. They are set by `nacar_apply_platform` in
  `cmake/nacar-platform.cmake`.
- `<windows.h>` is included only in `*-windows.cc` files, and it is the first
  system include in its own block.

## Consequences

What the repository does today, with the file that shows it:

- `.clang-tidy` sets `readability-identifier-naming` as follows:
  - `ClassCase`, `StructCase` and `EnumCase` are `CamelCase`.
  - `EnumConstantCase`, `FunctionCase`, `VariableCase` and `ParameterCase` are
    `camelBack`.
  - `PrivateMemberSuffix` is `_`.
  - `ConstexprVariableCase` and `GlobalConstantCase` are `UPPER_CASE`.
  - `NamespaceCase` is `lower_case`.
- The configuration has exemptions, each from an ADR:
  - `FunctionIgnoredRegexp` is `^(nacar_[a-z0-9_]+|LLVMFuzzerTestOneInput)$`
    (ADR 0002 and ADR 0003).
  - `StructIgnoredRegexp` is `^nacar_[a-z0-9_]+$` (ADR 0002).
  - `ParameterIgnoredRegexp` is `^out_app$` (ADR 0002).
  - `MethodIgnoredRegexp` lists the nine coroutine member names (ADR 0001).
  - ADR 0002 and ADR 0003 describe the function exemptions as two separate
    settings. `.clang-tidy` has one combined regex. The configuration is the
    one that applies.
- Enumerators are lowerCamelCase in the code, for example `Level::trace`
  (`include/nacar/base/log/level.hxx`), `Ambiguity::earliest`
  (`include/nacar/base/time/time-zone.hxx`) and `Kind::null`
  (`include/nacar/base/json/json.hxx`).
- Constants are UPPER_SNAKE, for example `constexpr auto GATES` in
  `tools/gates/tree-gate.cc` and `PLATFORM_MACRO_NAMES` in
  `tools/gates/banned-gate.cc`, and `inline constexpr ErrorDefinition
  NULL_ARGUMENT` in `include/nacar/abi-errors.hxx`.

Windows macros, how the clash is handled today:

- `cmake/nacar-platform.cmake` defines `WIN32_LEAN_AND_MEAN NOMINMAX UNICODE
  _UNICODE` for Windows targets.
- `tools/gates/banned-gate.cc` lists 31 names in `PLATFORM_MACRO_NAMES` (lines 66
  to 77). A use of one of them is reported as "is a macro on a supported
  platform". `min` and `max` are in `QUALIFIED_MACRO_NAMES` (line 79), so a
  scope qualifier allows them. The fixture is
  `tests/gates/banned/fail/platform-macro/`, and its ctest is
  `gate-banned-fail-platform-macro`.
- `<windows.h>` appears only in `src/base/id/secure-random-windows.cc`,
  `src/base/log/platform-sink-windows.cc`, `src/base/time/environment-windows.cc`
  and `src/base/time/tz-source-windows.cc`. `.clang-format` puts `<windows.h>` in
  its own block (priority 2), and `.clang-tidy` ignores it for
  `misc-include-cleaner` (`IgnoreHeaders: 'windows\.h'`).
- `docs/reference/platforms/windows.md` does not describe the macro list or
  `NOMINMAX`. The clash is handled in CMake, in the banned gate and in `RULES.md`.
- The list is fixed. A new macro that a platform defines must be added to
  `PLATFORM_MACRO_NAMES`. No header is parsed to find it.

Where the code differs from the proposal:

- §3.3 point 4 places platform headers in `platform/` folders. The repository puts
  them in `*-<platform>.cc` files next to their module, as
  [ADR 0004](0004-platform-support.md) decided.
- §4.1 C12 and §4.3 do not list the exemptions above. The exemptions come from the
  ADRs listed in the bullets.

Consequences of the rules themselves: the naming of `.nac` components is marked
`review` in `RULES.md`, because no tool checks `.nac` files yet.

## Alternatives

- Two constant styles, `UPPER_SNAKE` and `kName`. Rejected in §3.3 point 4.
- PascalCase enumerators, `Status::Listening`. Rejected in §28 item 10, because the
  same names must appear in `.nac`.
- Changing `FunctionCase` to `lower_case` in `src/capi`. Rejected in
  [ADR 0002](0002-c-abi-naming.md), because it would force the C++ helpers into
  snake case.

## Sources

- Proposal §3.3 point 4, §3.3 point 5, §4.1 C12, §4.3, §28 items 2 and 10,
  Appendix C 0005.
- Repository files: [RULES.md](../../RULES.md) (Naming),
  [.clang-tidy](../../.clang-tidy), [.clang-format](../../.clang-format),
  `cmake/nacar-platform.cmake`, `tools/gates/banned-gate.cc`,
  `tests/gates/banned/fail/platform-macro/`, `docs/reference/platforms/windows.md`.
- Microsoft, "Using the Windows Headers", which documents `WIN32_LEAN_AND_MEAN`
  (it defines it to exclude some APIs): https://learn.microsoft.com/en-us/windows/win32/winprog/using-the-windows-headers
  (fetched). That page does not describe `NOMINMAX`, and `NOMINMAX` was not
  checked against another source.
