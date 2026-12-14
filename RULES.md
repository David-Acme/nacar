# nacar rules

These rules are enforced by the compiler flags, clang-tidy, clang-format and
the test suite. A rule with no mechanical check is marked "review".

## Layout

- `include/nacar/` holds the public headers. Include them with angle brackets:
  `#include <nacar/base/error/result.hxx>`.
- `src/<layer>/` holds the private code. Each private header sits next to its
  `.cc` file and is included with quotes from `src/`, for example
  `"base/time/civil-date.hxx"`.
- `include/nacar/test/` holds test doubles such as `ManualClock`. It is public
  but only test targets link it.
- Unit tests are flat in `tests/unit/` and named `{module}-{subject}-test.cc`.
- Each layer is one CMake target. Dependencies point downward only.
- A `.cc` file includes what it uses and nothing else (`misc-include-cleaner`).

## Naming

| Element | Case | Example |
|---|---|---|
| Types, structs, classes, enums | PascalCase | `Instant`, `ErrorDefinition` |
| Functions, variables, parameters | lowerCamelCase | `formatInstant`, `timeOfDay` |
| Enumerators | lowerCamelCase | `Ambiguity::earliest` |
| Private members | lowerCamelCase with trailing `_` | `now_` |
| Constants and constexpr variables | UPPER_SNAKE | `INVALID_INSTANT`, `MAX_HOUR` |
| Namespaces | lower_case | `nacar::time_errors` |
| Files | kebab-case, `.hxx` or `.cc` | `civil-date.hxx` |
| `.nac` components | PascalCase | review |

## Errors

- Recoverable failures return `nacar::Result<T>`, which is
  `tl::expected<T, nacar::Error>`. Build a failure with `nacar::fail(...)`.
- Each module declares its catalog as
  `inline constexpr nacar::ErrorDefinition` objects in
  `namespace nacar::<module>_errors`. A code has the form
  `"<module>.<kebab-name>"` and the message is English.
- Match a failure with `nacar::is(error, catalog::NAME)`. The match compares
  the definition's address, so two catalogs never match each other.
- `Error::detail` is free text for logs and developers. Never show it to users.
- `throw`, `try`, `catch`, `dynamic_cast` and `typeid` are banned in `include`,
  `src` and `tests`. Exceptions and RTTI are off in library targets.
- The `Error::fields` list carries per-field validation failures.

## Attributes

- `[[nodiscard]]` is never written on functions, including methods and virtual
  functions.
- `[[nodiscard]]` is written on types. `tl::expected`, and therefore
  `Result<T>`, already carries it. `nacar::Task` will carry it when it exists.
- `modernize-use-nodiscard` is disabled for this reason. See
  `docs/decisions/0001-clang-tidy-baseline.md`.

## Parameters and dependencies

- Functions with three or more parameters take one parameter struct. Its
  fields are listed with designated initializers, and every field is named at
  the call site.
- Dependencies are injected by reference, usually through a `Dependencies`
  struct. A dependency is never a raw pointer that may be null.
- Classes keep their state private. Plain data is a `struct`.

## Style

- Declare locals `const auto` unless they change. Write `auto x = T{...}` when
  the type is spelled out on the right side.
- `enum class` only. `toString` and `fromString` exist only at the boundary
  (UI, files, network). An `Unknown` enumerator grants nothing.
- Use `#pragma once`.
- Use leading return types. Trailing return types are not used.
- Format with the repository `.clang-format`. Braces follow functions, classes,
  namespaces and enums on their own line. `if (...) {` stays on one line.

## Comments and suppressions

- No comments of any kind in C, C++ or CMake files. Documentation lives in
  `docs/`, and the API reference is generated from signatures.
- No `NOLINT`. A check that does not fit the code is either tuned in
  `.clang-tidy` through an ADR or the code is redesigned.

## Banned constructs

Checked by review and by clang-tidy where a check exists.

- C-style casts, `typedef`, `NULL`, C arrays.
- `std::bind`, the `printf` family, `<iostream>`, `std::endl`, `std::regex`.
- `std::future`, `std::async`, `goto`, `rand`, `volatile` used for
  synchronization.
- `time_t`, `std::tm`, `localtime*`, `gmtime*`, `strftime`, `mktime`.
- `std::chrono::system_clock::now()` outside `SystemClock`.
- Macros, except `NACAR_` platform and export macros and Catch2 macros in
  `tests/`.
- `new` and `delete`, and raw owning pointers. Use `std::unique_ptr`, arenas or
  handles.
- Global mutable state and singletons. The only root object is the `App` that
  `main` creates.
- `char8_t` and `u8` literals in the API. Strings are UTF-8 in `std::string` and
  `std::string_view`. UTF-16 appears only inside Windows `.cc` files.

## Time

Time uses `nacar::base` (`include/nacar/base/time/`):

- `Instant` is `std::chrono::sys_time<milliseconds>`, a UTC instant. Store and
  transmit instants as UTC. Text form is ISO 8601 with `Z`, produced by
  `formatInstant` and read by `parseInstant`.
- `CivilDate` is `std::chrono::year_month_day`, a calendar day with no zone.
  Text form is `YYYY-MM-DD`. Never use an `Instant` at midnight as a day.
- `Duration` is `std::chrono::milliseconds`. Durations are always typed. A
  parameter named `timeoutMs` as `int` is banned; take
  `std::chrono::milliseconds timeout`.
- `Clock` is injected. `SystemClock` is the only code that reads the system
  clock. Tests use `nacar::test::ManualClock`.
- Intervals are measured with `steady()`, never with wall time.
- Local time to instant conversion must choose an ambiguity policy
  (`earliest`, `latest` or `reject`). `TimeZone` is a port and is owned by a
  separate task.
- Text shown to users goes through the locale port, never through
  hand-written formats.
- Tests never depend on the process time zone and never sleep. Include
  daylight-saving, leap-day and year-end dates in tests.

## Tests

- Every unit ships with its test in the same change.
- Every public function and every error path has a test.
- Tests are deterministic. They use an injected clock, do not sleep, do not use
  the network and do not depend on the time zone.
- Unit test executables are named `nacar-test-<module>` and built by
  `nacar_unit_test`. Catch2 test names are plain English sentences.

## Include and build targets

- Library targets build with `-fno-exceptions -fno-rtti` (MSVC `/EHs-c- /GR-`).
- All targets build with the strict warning set in
  `cmake/nacar-warnings.cmake`, and with `-Werror` when `NACAR_WERROR` is on.
- Sources are listed explicitly in CMake. `file(GLOB)` is banned.

## Definition of done

- Builds with no warnings on GCC and on Clang, with `-Werror`.
- `clang-tidy` reports zero diagnostics for every `.cc` file under the
  repository `.clang-tidy`.
- `clang-format --dry-run -Werror` is clean on every C++ file.
- Tests pass under the `asan` and `tsan` presets.
- Every public function and every error path is tested.
- No comments, no `NOLINT`, no banned construct, and no `[[nodiscard]]` on a
  function.
- Documentation for user-visible behaviour is in `docs/`, in the same change.
