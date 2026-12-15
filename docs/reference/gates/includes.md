# Includes gate

`nacar-gate includes <root>` enforces the split between public and private
headers (the Layout section of `RULES.md`).
Public headers live in `include/nacar/` and are included with angle brackets,
as `<nacar/base/time/instant.hxx>`. Private headers sit next to their `.cc` in
`src/<layer>/`, or in `tools/` and `tests/support/`, and are included with
quotes from the root of their tree. Sources are in
`tools/gates/includes-gate.{hxx,cc}`. The gate runs over the repository in
ctest (`gate-includes-tree`), its fixtures are in `tests/gates/includes/`, and
its unit tests are in `tests/unit/tools-includes-gate-test.cc`.

## The rules

| Rule | Check |
|---|---|
| a | `#include <nacar/...>` must name a file under `include/nacar/`, or a generated header in the allowlist below. |
| b | A file under `include/` must not use a quoted include, and must not use an angle include that resolves into a private root. |
| c | A quoted include in `src/`, `tools/` or `tests/` must resolve from a root listed below. A quoted `"nacar/..."` fails: public headers use angle brackets. |
| d | An angle include must not name a private path, as in `<base/time/tz-source.hxx>`. |
| e | A generated header is accepted only when it is in the allowlist. |
| f | `#include_next`, an include named by a macro (`#include HEADER`), a missing or malformed header name, and a `..` segment all fail. |

Only directives are read, so an include in a comment or a string literal is
not checked. Files outside C++ (CMake, `.in` templates) are not read.

## Resolution roots

A quoted include is resolved from the roots of the file that includes it, not
from the directory of the including file:

| Including file | Roots, in order |
|---|---|
| `src/...` | `src/` |
| `tools/...` | `tools/`, then `src/` |
| `tests/...` | `src/`, then `tools/`, then `tests/support/` |
| `include/...` | none: quoted includes are not allowed |
| anything else | none: quoted includes are not allowed |

The compiler also searches the directory of the including file first. The gate
fails a quoted include when a file exists at that directory plus the same
relative path, and it does not resolve to the root file, because the compiler
would take that file instead.

An angle include that names a file under `src/`, `tools/` or `tests/support/`
is a private path (rule d). An angle include that matches no file in the tree
is a system or third-party header and is not checked.

## Generated headers

The build writes these headers into the build tree, so the gate cannot find
them. They are listed in `GENERATED_HEADERS` in `tools/gates/includes-gate.cc`,
which is the one place to add a name:

| Header | Include form | Written by |
|---|---|---|
| `nacar/base/log/log-config.hxx` | `<nacar/...>`, a public header | `src/base/log/CMakeLists.txt` |
| `tzdata-config.hxx` | `"..."` | `cmake/nacar-tzdata.cmake` |
| `embedded-file.hxx` | `"..."` | `cmake/nacar-embed.cmake` |
| `jsonTestSuiteFiles.hxx` | `"..."`, one per `nacar_embed_files` NAME | `cmake/nacar-embed.cmake` |
| `embedFixtureFiles.hxx` | `"..."`, one per `nacar_embed_files` NAME | `cmake/nacar-embed.cmake` |
| `cldrPluralSampleFiles.hxx` | `"..."`, one per `nacar_embed_files` NAME | `cmake/nacar-embed.cmake` |
| `cldrPluralToolFiles.hxx` | `"..."`, one per `nacar_embed_files` NAME | `cmake/nacar-embed.cmake` |

A new `nacar_embed_files(NAME x)` needs `x.hxx` added to the list, or its
test fails rule c.

## What it reports

| Message | Meaning |
|---|---|
| `<nacar/x.hxx> is not a public header under include/` | Rule a. |
| `a header under include/ must not use quoted includes` | Rule b. |
| `<x.hxx> is a private header, include it with quotes` | Rule d. |
| `"nacar/x.hxx" is a public header, include it with angle brackets` | Rule c. |
| `quoted include "x.hxx" does not resolve from the allowed roots` | Rule c: no root has the file. |
| `quoted include "x.hxx" resolves from the including directory first` | Rule c: a file beside the includer shadows the root file. |
| `quoted includes are only allowed under src/, tools/ and tests/` | Rule c: a quoted include in another folder, such as `examples/`. |
| `include path must not use .. segments` | Rule f. |
| `#include_next is not allowed` | Rule f. |
| `#include with a macro name is not allowed, name the header` | Rule f. |
| `#include needs a header name`, `malformed #include` | Rule f. |

The report gives the file and the line of the directive, as `path:line: message`.
A file the scanner cannot read reports the scanner's message, as in the other
gates.

## Fixing a report

Change the include to the form the rule asks for. A quoted include of a public
header becomes an angle include, and a private header in angle brackets becomes
a quoted include from its root. If a sibling header is included by its bare
name, name it from the root instead, as in `"gates/violation.hxx"`. A generated
header that is not in the allowlist needs its name added there, with the file
that writes it.
