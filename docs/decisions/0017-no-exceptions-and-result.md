# 0017. No exceptions and no RTTI in the core; Result and ErrorDefinition

Status: Accepted, 2026-12-15 (owner).

## Context

Proposal §28 item 1 is the owner's decision: exceptions are forbidden in the
core, in the plugins and at the C boundary. The application logic decides for
each app, and the templates use `Result`. This record records that item. It also
covers Appendix C 0004.

The proposal gives the reasons in §3.3 point 2. An exception cannot cross the C
ABI. Coroutines and threads must catch and carry it by hand. Compiling without
exceptions makes mobile binaries smaller. Explicit control flow is easier for an
agent to follow. §7.1 sets the error model: `nacar::Result<T>` is an alias of
`tl::expected<T, nacar::Error>`, and each module has a catalog of
`ErrorDefinition` objects.

What the repository has:

- Library targets are built with `-fno-exceptions -fno-rtti`. The flags come from
  `nacar_apply_no_exceptions` in `cmake/nacar-module.cmake`. It is called by
  `nacar_module`, by the C ABI target `nacar_capi`
  (`src/capi/CMakeLists.txt`) and by `nacar-gate` (`tools/gates/CMakeLists.txt`).
  Unit tests, probes and fuzz targets do not get the flags.
- `tools/gates/banned-gate.cc` reports `throw`, `try`, `catch`, `dynamic_cast`
  and `typeid`. Fixtures are in `tests/gates/banned/fail/`. `RULES.md` (section
  Errors) bans them in `include`, `src` and `tests`.
- `include/nacar/base/error/result.hxx` defines `Result<T>` as
  `tl::expected<T, Error>`, and `fail(definition, detail)`, which returns
  `tl::unexpected<Error>`.
- `include/nacar/base/error/error-definition.hxx` defines `ErrorDefinition` with
  two `std::string_view` fields, `code` and `message`. It defines `Error` with a
  pointer to its definition, a `detail` string and a list of `FieldError`. It
  defines `is(error, definition)`, which compares the addresses.
- Each module with errors has a catalog header: `async-errors.hxx`,
  `id-errors.hxx`, `json-errors.hxx`, `money-errors.hxx`, `text-errors.hxx`,
  `time-errors.hxx` and `validate-errors.hxx`, plus `abi-errors.hxx` at the
  top of `include/nacar/`. Their namespaces are `nacar::<module>_errors`.
- `Task` in `include/nacar/base/async/task.hxx` is declared `class [[nodiscard]]
  Task` (line 20). Its awaiter rejects a `Result` co_await in a coroutine of the
  wrong kind with a `static_assert` that points to `nacar::attempt` (lines 174
  to 182 and 228 to 233).

## Decision

- The core and the library targets are compiled with `-fno-exceptions -fno-rtti`
  (or `/EHs-c- /GR-` on MSVC). `throw`, `try`, `catch`, `dynamic_cast` and
  `typeid` do not appear in `include/`, `src/` or `tests/`.
- A recoverable failure returns `nacar::Result<T>`. A failure is built with
  `nacar::fail(...)`. A module declares its errors as
  `inline constexpr nacar::ErrorDefinition` objects in `nacar::<module>_errors`.
  A caller tests for one error with `nacar::is(error, catalog::NAME)`.
- The C boundary carries no exceptions. ADR 0002 and ADR 0015 hold this.
- The rule for application code and for plugins is not decided here. §28 item 1
  says the app logic decides, and no app or plugin exists yet.

## Consequences

- Control flow is explicit in the library. ADR 0002 records that an allocation
  failure aborts the process, because no exception crosses the boundary.
- `tl::expected` is a direct dependency (`tl-expected/1.2.0`, CC0 in the
  recipe; see [ADR 0014](0014-mit-licence.md)).
- `Error::definition` is a non-owning pointer. `RULES.md` bans owning raw pointers
  only, so this is allowed.
- Where the code differs from the proposal:
  - §28 item 1 forbids exceptions in the core, the plugins and the C boundary.
    `RULES.md` also bans the keywords in `tests/`, so the rule is stricter than
    §28 for test code. Test executables are still built with exceptions enabled,
    because the flags are applied to library targets only.
  - §7.1 gives an example of a catalog with a Spanish message. `RULES.md` (section
    Errors) says the message is English. The catalogs in the repository use
    English messages, for example `abi-errors.hxx`.
  - §7.1 says `co_await` on a `Result` inside `Task<T>` returns the value, or ends
    the coroutine with the error. The repository enforces the coroutine kinds
    with `static_assert` messages (`task.hxx`, lines 174 to 182 and 228 to 233).
    Whether the runtime path matches §7.1 was not checked for this record.
- The probe `tests/probes/base-async-probe.cc` has the scenarios `escape-void`
  and `escape-value`. The probe test expects an abort for each of them.

## Alternatives

- Exceptions in the core. Rejected in §3.3 point 2, for the reasons in Context.
- Error codes as plain `int` values. Rejected in §7.11, which lists them as
  forbidden next to `Result` and `ErrorDefinition`.
- `std::expected` when C++23 is available. §7.1 says the alias changes to
  `std::expected` without changing the code. This record does not change the
  alias.

## Sources

- Proposal §3.3 point 2, §4.1 C2, §6.2, §7.1, §7.11, §28 item 1, Appendix A
  (row `ErrorDefinition` + `throw`), Appendix C 0004.
- Repository files: `cmake/nacar-module.cmake`, `tools/gates/banned-gate.cc`,
  `include/nacar/base/error/`, `include/nacar/base/async/task.hxx`,
  `tests/probes/base-async-probe.cc`, [RULES.md](../../RULES.md).
- `tl-expected` (tl::expected, by TartanLlama), listed in proposal Appendix D.
- [ADR 0002](0002-c-abi-naming.md) and [ADR 0015](0015-cpp20-core-and-c-abi.md).
