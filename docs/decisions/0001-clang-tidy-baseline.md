# 0001. clang-tidy baseline and the [[nodiscard]] policy

Status: Accepted, 2026-12-14.

## Context

clang-tidy starts from zero diagnostics. Every check that is excluded or tuned
needs a recorded reason, so that a future change to `.clang-tidy` has to answer
the same question again. The checks not listed here are enabled as the
`.clang-tidy` file has them.

## Decision

The repository `.clang-tidy` is the baseline. It enables `bugprone-*`,
`cert-err33-c`, `clang-analyzer-*`, `concurrency-*`, `cppcoreguidelines-*`,
`misc-*`, `modernize-*`, `performance-*`, `portability-*`, the readability
checks listed there and `WarningsAsErrors: '*'`. The exclusions and tuned
options below are the only changes.

## cppcoreguidelines-avoid-magic-numbers (excluded)

Render and SIMD code is full of layout and unit constants whose meaning is
clear in context. Forcing named constants there hides the arithmetic. Reactivate
it if the first full phase shows it is not needed.

## cppcoreguidelines-pro-bounds-pointer-arithmetic (excluded)

Rasterizers and batching code walk buffers with pointers on purpose. The check
would force `std::span` rewrites in hot loops. Reactivate it if the hot loops
do not need pointer walks.

## cppcoreguidelines-avoid-const-or-ref-data-members (excluded)

Dependencies are injected by reference, for example `EventRepository& events_`.
The check would push authors to pointers, which can be null. A null
dependency is worse than a reference that is always bound.

## cppcoreguidelines-pro-bounds-avoid-unchecked-container-access (excluded)

The check requires `.at()`, which throws, and exceptions are banned in the core.
The bounds checks come from the hardening flags instead, in every configuration
(debug, sanitizer, coverage and release, GCC and Clang):

- libstdc++: `-D_GLIBCXX_ASSERTIONS` is defined on every nacar target, so
  `operator[]` aborts with an assertion when the index is out of range.
- libc++: when `cmake/nacar-hardening.cmake` detects libc++ with
  `check_cxx_symbol_exists(_LIBCPP_VERSION ...)`, it defines
  `_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST`.

The `hardening-bounds` test (`tests/hardening/bounds-probe.cc`, run by
`cmake/nacar-hardening-check.cmake`) indexes a vector out of range and requires
the abort and the libstdc++ assertion text. It runs in every preset.

## misc-non-private-member-variables-in-classes (excluded)

Plain data is a `struct`: parameter structs (C5), `ErrorDefinition`, `Error` and
`FieldError` are aggregates with designated initializers. Classes keep their
state private, so the check would only add noise. This exclusion is not argued
in design section 4.3; it was added in this baseline.

## modernize-use-trailing-return-type (excluded)

The house style, inherited from Argus and expressed in `.clang-format`, uses
leading return types. Design section 4.3 lists this exclusion without a reason;
the reason recorded here is style consistency.

## portability-avoid-pragma-once (excluded)

`#pragma once` is kept, as in Argus. Every target compiler supports it.

## modernize-use-nodiscard (excluded)

See the [[nodiscard]] policy below. The check would require the attribute on
every getter and every virtual function, which the policy forbids.

## bugprone-easily-swappable-parameters.MinimumLength: 3 (tuned)

The check flags three or more consecutive parameters of the same type, which is
the case rule C5 turns into a parameter struct. Two-parameter functions are not
flagged.

## cppcoreguidelines-special-member-functions.AllowSoleDefaultDtor: true (tuned)

Interfaces such as `Clock` and `TimeZone` declare only `virtual ~Clock() =
default;`, without the rule of five. The check would otherwise demand the whole
set on every port.

## bugprone-suspicious-stringview-data-usage.AllowedCallees: '::std::from_chars' (tuned)

`std::from_chars` takes a complete range, so passing `string_view::data()` with
the matching size is safe. Other callees are still checked.

## misc-include-cleaner (enabled, observed behaviour)

`misc-include-cleaner` is the automated include gate. In this repository it did
not attribute the template argument in `std::chrono::floor<std::chrono::days>`
to `<chrono>`, although `<chrono>` is included. The code uses
`std::chrono::floor<std::chrono::sys_days::duration>` instead, which the check
accepts and which names the same type.

## misc-include-cleaner.IgnoreHeaders in tools/gates (tuned)

`tools/gates/.clang-tidy` inherits the root file and sets
`IgnoreHeaders: 'windows\.h;(^|/)stdlib\.h;bits/types/siginfo_t\.h;bits/types/idtype_t\.h'`.
The root `windows\.h` entry is recorded in ADR 0018. This entry exists for the
POSIX wait API in `tools/gates/process-linux.cc` (`waitid`, `P_PID`, `WEXITED`,
`siginfo_t`, `si_status`). No other directory uses it, so the root config does
not get these patterns.

Root cause, from the glibc headers in this environment:

- `.clang-format` puts project headers first, and they include `<string>`. That
  reaches libstdc++ `<cstdlib>` and then glibc `<stdlib.h>` with the XPG macros
  enabled.
- glibc `stdlib.h` lines 42-45 include `<bits/waitflags.h>` when `_SYS_WAIT_H`
  is not yet defined. So `WEXITED` reaches the translation unit through
  `<stdlib.h>`.
- glibc `sys/wait.h` lines 46-49 skip `<bits/waitflags.h>` when `_STDLIB_H` is
  defined. `misc-include-cleaner` then names `<stdlib.h>` as the provider of
  `WEXITED`, and `modernize-deprecated-headers` rejects `<stdlib.h>`. The two
  checks contradict each other, and no include order or source change resolves
  it.
- `siginfo_t`, `P_PID` and `idtype_t` come from the private glibc headers
  `bits/types/siginfo_t.h` and `bits/types/idtype_t.h`, which `sys/wait.h`
  includes. Neither is a public header, and the Android NDK sysroot has neither
  file, so including them directly is not an option.

Scope:

- `(^|/)stdlib\.h` ignores the unqualified header only. `<cstdlib>` names such as
  `std::getenv` still get the finding.
- `bits/waitflags.h` is not listed. It is never the provider in this setup.
- glibc only. Bionic does not define these names in these headers. Tidy runs on
  the host, not on Android, so the entry hides nothing in the Android build.
- Any other directory that needs the POSIX wait API gets its own scoped entry in
  its own `.clang-tidy`, never the root config.

Narrowness, measured in scratch copies and not committed:

- `std::getenv` in `tools/gates/measurement-environment.cc` with `<cstdlib>`
  removed: `misc-include-cleaner` reports `no header providing "std::getenv"`.
- `<unistd.h>` removed from `tools/gates/process-linux.cc`: findings for `read`,
  `pipe2`, `close` and `STDOUT_FILENO`.
- Unmodified `tools/gates/process-linux.cc` under this entry: no findings.

Upstream: the clang-tidy page for `misc-include-cleaner`
(`https://clang.llvm.org/extra/clang-tidy/checks/misc/include-cleaner.html`,
labelled 24.0.0git) documents `IgnoreHeaders` as regular expressions "that match
this regular expression as a suffix" for "disable insertion/removal". A search
found no upstream report of the glibc `stdlib.h`/`WEXITED` conflict, so none is
cited.

## readability-identifier-naming: enumerators in lowerCamelCase (tuned)

Enumerators use lowerCamelCase, such as `Status::listening`, so that the same
names appear in C++ and in `.nac`. This is decision 10 of design section 28;
Argus does not fix it.

## readability-identifier-naming.MethodIgnoredRegexp (tuned, module base-async)

The C++20 coroutine protocol fixes the member names of awaiters and promises:
`await_ready`, `await_suspend` and `await_resume` (see `[expr.await]`), and
`initial_suspend`, `final_suspend`, `unhandled_exception`, `return_value`,
`return_void` and `get_return_object` (see `[dcl.fct.def.coroutine]`). The
compiler looks them up by these exact names, so they cannot take lowerCamelCase.
The regex accepts exactly these nine names for methods and leaves every other
method under the `camelBack` rule. Free functions and variables are not
affected.

## [[nodiscard]] policy

- Functions never carry `[[nodiscard]]`, including methods and virtual
  functions.
- Types carry it. `tl::expected`, and therefore `nacar::Result<T>`, already
  does. `nacar::Task` will carry it when it exists.
- `modernize-use-nodiscard` stays disabled because it would demand the
  attribute on functions.

## Hardening and release configuration

The flags are described in `RULES.md`, section Hardening. This ADR relies on
them only for the `operator[]` check above. Release presets build at `-O2`.
The libc++ branch is not exercised in this repository yet, because no libc++
headers are installed; the libstdc++ branch is exercised by `hardening-bounds`
in every preset.

## bugprone-bitwise-pointer-cast (excluded in src/text only)

The text module hands `std::byte` spans to HarfBuzz (`const char*`) and FreeType
(`const FT_Byte*`), so one pointer conversion per API is unavoidable. The only
form the baseline accepts is `std::bit_cast`: `reinterpret_cast` is rejected by
`cppcoreguidelines-pro-type-reinterpret-cast`, and a cast through `void*` by
`bugprone-casting-through-void`. This check flags `std::bit_cast` between
pointers and recommends `reinterpret_cast`, so it is disabled by
`src/text/.clang-tidy` (`InheritParentConfig: true`) and nowhere else. Reactivate
it if the text module stops converting byte pointers, for example by owning a
copy of the font data.

## misc-no-recursion (excluded in src/compiler/syntax only)

ADR 0022 decision 6 asks for a hand-written recursive descent parser, and that
design is recursive by nature. The check flags every function on a recursive
call chain, so it would reject the parser design itself. The stack is bounded
by the nesting limit instead: `MAX_NESTING_DEPTH` (96, in
`src/compiler/syntax/parser.hxx`) is checked on every recursive entry, which is
the expression, unary, and block bodies of components, `when` and `for`. Binary
operator levels recurse at most six deep. The exclusion is applied by
`src/compiler/syntax/.clang-tidy` (`InheritParentConfig: true`) and nowhere else.
Reactivate it for a module that recurses without such a bound.

## Consequences

Any new exclusion or tuned option is added here in the same change, with its
reason. No `NOLINT` comments are added. A check that does not fit the code leads
to a redesign or to a new decision in this folder.
