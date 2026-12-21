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
| a | `#include <nacar/...>` must name a file under `include/nacar/`, or a generated header from the table in Generated headers. |
| b | A file under `include/` must not use a quoted include, and must not use an angle include that resolves into a private root. |
| c | A quoted include in `src/`, `tools/` or `tests/` must resolve from a root listed below. A quoted `"nacar/..."` fails: public headers use angle brackets. |
| d | An angle include must not name a private path, as in `<base/time/tz-source.hxx>`. |
| e | A generated header is accepted only when a CMake file of the tree writes it (see Generated headers). |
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

Some headers are written into the build tree, so the gate cannot find them on
disk. It takes their names from the CMake files of the tree: every
`CMakeLists.txt` and `*.cmake` file outside `build/` and `tests/gates/`.

| Header | Include form | Derived from |
|---|---|---|
| `<NAME>.hxx` for each `nacar_embed_files(... NAME <NAME> ...)` call | `"..."` | the `NAME` value of the call |
| the basename of each `file(CONFIGURE OUTPUT <dir>/<basename> ...)` call | `"..."` | the output file, for example `tzdata-config.hxx` |
| `embedded-file.hxx` | `"..."` | the runtime header that `nacar_embed_files` writes; always allowed |
| `nacar/base/log/log-config.hxx` | `<nacar/...>` | the only explicit entry, in `tools/gates/includes-gate.cc` |

A new `nacar_embed_files` NAME needs no gate change: its header is allowed as
soon as the call exists in a CMake file of the tree. A quoted include that no
call names is reported under rule c.

How the names are read:

- Comments are ignored: `#` to the end of the line, and bracket comments
  `#[[ ... ]]`.
- Quoted and bracket arguments are ignored, so a name that only appears in a
  string or a bracket argument does not count.
- The command names are case-insensitive, as in CMake. `NAME` must be followed
  by a C++ identifier, so `NAME ${X}` names nothing.
- A `function(nacar_embed_files)` definition has no call and names nothing.
- Only `file(CONFIGURE OUTPUT ...)` counts. `file(WRITE ...)` names nothing.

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
name, name it from the root instead, as in `"gates/violation.hxx"`. A quoted include
of a generated header that no CMake file writes is a real problem: add the
`nacar_embed_files` call or the `file(CONFIGURE OUTPUT)` call that writes it.
