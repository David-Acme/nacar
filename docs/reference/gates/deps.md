# Dependency gate

`nacar-gate deps <root>` enforces rule A1 of the architecture: a layer is a
folder under `src/` and a CMake target, and dependencies point down the layer
order only. Sources are in `tools/gates/deps-gate.{hxx,cc}`. The gate runs over
the whole repository in ctest (`gate-deps-tree`), its fixtures are in
`tests/gates/deps/`, and its unit tests are in `tests/unit/tools-deps-gate-test.cc`.

## Layers

The table in `tools/gates/deps-gate.cc` lists the layers from the bottom up.
A folder belongs to the layer of the longest table row that it starts with, so
`src/base/time/tzdata` belongs to `base/time`.

| Layer | Folders | Level |
|---|---|---|
| base | `base/async`, `base/error`, `base/id`, `base/json`, `base/locale`, `base/log`, `base/memory`, `base/money`, `base/text`, `base/time`, `base/validate` | foundation |
| platform | `platform` | L0 |
| gpu | `gpu` | L1 |
| render | `render` | L2 |
| text | `text` | L3 |
| layout | `layout` | L4 |
| scene | `scene` | L4 |
| frame | `frame` | L5 |
| runtime | `runtime` | L5 |
| input | `input` | L6 |
| app | `app` | L6 |
| compiler | `compiler` | L7 |
| kit | `kit` | L8 |
| capi | `capi`, and the root headers `include/nacar/*.h*` | public boundary |

The base modules are listed one by one, so a new base module must be added to
the table on purpose. Every other layer is matched by its folder and everything
below it.

`layout` and `scene` are both at L4. The table order decides the one way:
`scene` may depend on `layout`, and `layout` may not depend on `scene`. Yoga
holds no scene nodes, so the scene layer is the one that uses the layout.

## What it reads

- `nacar_module(NAME <name> ... DEPENDS ...)` and `target_link_libraries(...)`
  in every CMake file under `src/`. A `nacar::<name>` item is an edge from the
  folder of the file to the folder that declares `<name>`. The declared names
  are the `NAME` of each `nacar_module` and the alias of each
  `add_library(nacar::<name> ALIAS ...)`. Third-party targets are ignored.
  A `nacar::<name>` inside a generator expression counts at any depth, whatever
  its condition, as in `$<$<CONFIG:Debug>:nacar::x>` or
  `$<TARGET_NAME:nacar::x>`. Each target separated by `;` or `,` in one item
  counts too.
- A `${VAR}` in a DEPENDS or link list, also inside a generator expression, is
  replaced by the values that the same CMake file gives `VAR` with `set` or
  `list(APPEND ...)`.
- Every `#include <nacar/...>` in a file under `src/` or `include/nacar/`. A
  quoted include counts when its folder is in the table, as in
  `#include "base/time/civil-date.hxx"`. Other third-party includes are ignored.
  Lines inside a comment are not includes.

A folder with several targets, such as `base/time` with `base-time` and
`base-time-tzdata`, is one node. A folder without a target of its own, such as
`base/time/tzdata`, is part of its nearest folder with a target.

## What it reports

| Message | Meaning |
|---|---|
| `layer X must not depend on layer Y, which is above it` | An edge goes to a higher layer. |
| `layer X must not depend on layer Y, which is at its level and declared after it` | An edge goes sideways against the table order. |
| `dependency cycle: a -> b -> a` | Modules depend on each other in a loop. Base submodules count too. |
| `undeclared dependency on Y, which X does not list in DEPENDS` | An include reaches a folder that no CMake DEPENDS or link of X names. Transitive links do not count. |
| `layer table has no row for folder 'F'` | A folder with sources or a target is not in the table. |
| `nacar::N is not declared under src/` | A DEPENDS names a target that no CMake file under `src/` declares. |
| `cannot resolve ${V}: this CMake file does not set it` | A DEPENDS variable has no value in its file. |
| `cannot parse generator expression 'X': '$<' and '>' do not pair up` | A `$<` has no closing `>`, or a `>` closes nothing. The item's `nacar::` names are still read. |

The CMake reports point at the line of the `nacar::` item, and the include
reports at the include line. A file the scanner cannot read is reported with
the scanner's message, as in the other gates.

## Choices

- Test doubles in `include/nacar/test/` are outside the layering. Only tests
  link them, so the gate does not read them, and an include of them from `src/`
  is not reported. `src/base/time/fixed-zone.cc`, `src/base/time/time-zone.cc`
  and `src/base/log/capture-sink.cc` include them today.
- Root headers under `include/nacar/` belong to `capi`.
- A generator expression is read statically: every branch counts, whatever
  its condition. `$<$<PLATFORM_ID:Android>:nacar::x>` is an edge on every
  platform.
- The gate checks `src/` and public headers. It does not check `tests/`,
  `tools/` or `examples/`.

## Fixing a report

Move the code to the layer it belongs to, or move the dependency out of the
lower layer. A new module needs a CMake target and a row in the layer table.
A new dependency needs its DEPENDS entry in the module that includes the header.
