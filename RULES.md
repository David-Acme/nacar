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
- `FieldError` and `Error` compare with `==`. `Error` compares its definition
  by address, so an error from one catalog never equals an error from another,
  even with the same text. `ErrorDefinition` has no `==`: a definition's
  identity is its address.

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
  the call site. The `nacar-parameter-struct` clang-tidy check enforces this
  for functions, lambdas and declarations (ADR 0034, `docs/reference/gates/parameters.md`).
  A signature that a system header fixes is exempt: an override of a system
  virtual, a function address passed to a system function, a replaceable
  global allocation function, or a redeclaration of a system function.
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
- Preprocessor conditionals (`#if`, `#ifdef`, `#ifndef`, `#elif`, `#else`,
  `#endif`) and `#define`, except: `NACAR_` platform and export macros and
  their guards, the `_WIN32` test that selects `NACAR_API` and the
  `#ifdef __cplusplus` / `extern "C"` block in `include/nacar/nacar.h`, and
  Catch2 macros in `tests/`. `#pragma once` and
  `#include` are always allowed.
- Platform-specific code lives in separate files, not in `#ifdef` blocks:
  `<stem>-<suffix>.cc`, with suffix `linux`, `android`, `posix`, `apple`,
  `macos`, `ios` or `windows`. `nacar_platform_source` in
  `cmake/nacar-platform.cmake` takes the first suffix found in the platform's
  search order (`docs/decisions/0004-platform-support.md`). A platform with no
  file is a CMake `FATAL_ERROR`.
- In `*-windows.cc` files `<windows.h>` is the first system include, in its own
  block (`.clang-format` keeps it there), because the Windows SDK headers need
  the architecture macros it defines. The API headers that declare what the file
  uses follow it; `misc-include-cleaner` ignores `windows.h`.
- `new` and `delete`, and raw owning pointers. Use `std::unique_ptr`, arenas or
  handles.
- Global mutable state and singletons. The only root object is the `App` that
  `main` creates. Four states are the only exception: the log configuration,
  the UUIDv7 monotonic counter, the time-zone database cache, and the current
  executor of each thread (`thread_local`, set only by executors while they run
  a handle). The first three each live in one `.cc` file inside an anonymous
  namespace, are guarded by `std::mutex` (or `std::once_flag` for one-time
  initialisation, or `std::atomic` for a value read without the lock), and are
  never exposed as mutable globals.
- `char8_t` and `u8` literals in the API. Strings are UTF-8 in `std::string` and
  `std::string_view`. UTF-16 appears only inside `-windows.cc` and `-icu.cc`
  files.
- Identifiers that a supported platform defines as macros, such as `OVERFLOW`,
  `ERROR`, `far` and `near`. The list is `PLATFORM_MACRO_NAMES` in
  `tools/gates/banned-gate.cc`. `min` and `max` are allowed only with a scope
  qualifier, as in `std::max` or `std::numeric_limits<T>::max()`.
- Compiler builtins: an identifier that starts with `__builtin_`, in any C or
  C++ file and in the `.hxx.in` templates. MSVC has none of them, while GCC and
  Clang accept them, so the build breaks only on Windows. Use `std::bit_cast`,
  the `<bit>` functions (`std::popcount`, `std::countl_zero`,
  `std::countr_zero`), `std::numeric_limits` checks before the arithmetic, or
  `[[likely]]` and `[[unlikely]]`. The banned gate names the identifier in each
  violation.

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
- Supported years are 0000 to 9999 in UTC, for both instants and calendar
  dates. `formatInstant` returns `time.instant-out-of-range` for an instant
  outside that range, and `parseInstant` returns the same code when a valid text
  moves the instant out of it (for example `9999-12-31T23:59:59-01:00`).
  `formatCivilDate` returns `time.invalid-date` for a year outside 0000 to 9999
  or a day that does not exist (February 30, month 13). There is no silent output
  outside the range.
- Text in and out follows RFC 3339 section 5.6. Its NOTE says the `T` and `Z`
  characters may be lower case (`t` and `z`), and `parseInstant` accepts both
  cases. A space in place of `T` is rejected. `formatInstant` always writes
  upper case.
- Tests never depend on the process time zone and never sleep. Include
  daylight-saving, leap-day and year-end dates in tests.

## Logging

`nacar::log` (`include/nacar/base/log/log.hxx`) writes one line per record:

- The calls are `nacar::log::trace`, `debug`, `info`, `warn` and `error`. The
  format string is checked at compile time, as in
  `nacar::log::info("db opened in {} ms", elapsed)`.
- The build's minimum level is the CMake option `NACAR_LOG_MIN_LEVEL`. Its
  default is `debug` for Debug builds and `info` otherwise. A call below that
  level is removed at compile time, and a call below the runtime level set by
  `configure` is never formatted. The caller still evaluates the arguments.
- A record is `YYYY-MM-DDThh:mm:ss.mmmZ level message`, in UTC from the
  injected `Clock`. An instant outside years 0000 to 9999 is written as
  `@<epochMs>`, so no record is dropped.
- Control characters in a message are written as `\xHH` and a backslash as
  `\\`. A record is therefore always one line. The `Record` keeps the message
  unchanged.
- The log configuration is process-wide. The level is an atomic that a call
  reads without a lock, and the sink and clock are guarded by a mutex. A sink is
  called under that mutex, so a sink must not log. A sink or clock must outlive
  its use: `configure` replaces both, and nothing uses the old one afterwards.
- Messages at `info` and above carry no user content.

## Tests

- Every unit ships with its test in the same change.
- Every public function and every error path has a test.
- Tests are deterministic. They use an injected clock, do not sleep, do not use
  the network and do not depend on the time zone.
- Unit test executables are named `nacar-test-<module>` and built by
  `nacar_unit_test`. Catch2 test names are plain English sentences.
- Unit tests contain no POSIX or Win32 calls (`fork`, `pipe`, `dup2`, `getpid`,
  `geteuid`, `<unistd.h>`, `<sys/wait.h>`, `<windows.h>`). A behaviour that ends
  the process or writes to a standard stream is a probe: `nacar_probe_test`
  builds `nacar-probe-<name>`, and `cmake/nacar-check-probe.cmake` runs one
  scenario and accepts only the expected outcome (an abort, or identical stdout
  and stderr). A probe that cannot start, exits 0 or exits 1 fails.
- Allocation tests (`tests/alloc/`) count `operator new` calls. They are not built
  where that count does not measure nacar: under ThreadSanitizer, whose runtime
  defines `operator new`, and with the MSVC STL at `_ITERATOR_DEBUG_LEVEL` other
  than 0, where every container construction allocates a `_Container_proxy`. They
  run in every other configuration, MSVC release included.

## Hardening

Every library and test target gets these flags from `nacar_module` and
`nacar_unit_test`. The table is the ELF set (Linux and Android) plus the flags
every non-MSVC compiler gets. The Mach-O, MinGW and MSVC/clang-cl rows are in
`docs/decisions/0004-platform-support.md`.

| Flag or definition | Configs | Purpose |
|---|---|---|
| `-D_GLIBCXX_ASSERTIONS` | all | `operator[]` and other bounds checks in libstdc++ |
| `_LIBCPP_HARDENING_MODE_FAST` | all, when libc++ is detected | the libc++ equivalent |
| `-fstack-protector-strong` | all non-MSVC | stack canaries |
| `-fstack-clash-protection` | ELF | stack-clash probes |
| `-fcf-protection=full` (x86_64) | ELF | control-flow (CET) branch protection |
| `-mbranch-protection=standard` (aarch64) | ELF | pointer authentication and BTI |
| `-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3` | ELF, Release, RelWithDebInfo, MinSizeRel, no sanitizer | checked libc calls |
| `-Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack` | ELF, on linked targets | read-only relocations and non-executable stack |

Release targets also get `-O2` (not CMake's `-O3`), ThinLTO or `-flto=auto`
through `CheckIPOSupported`, `-ffunction-sections -fdata-sections` and
`-Wl,--gc-sections` (`-Wl,-dead_strip` on Mach-O). Release targets on GCC and
Clang use the LTO-aware archive tools (`gcc-ar`, `llvm-ar`).

`hardening-bounds` (in `tests/hardening/`) runs a probe that indexes a vector
out of range and checks that it aborts with the libstdc++ assertion, so the
claim above is tested in every preset.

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
- The change implements the recommended solution, not a quick route: no
  approximation that is wrong for an accepted input, no hidden symptom, no
  temporary stand-in (`docs/decisions/0031-recommended-solution-not-the-quick-route.md`).
  Review.
