# Licenses gate

`nacar-gate licenses <root>` checks that every third-party component the build
or the tests use is under a license in one of the two allowlists. The gate runs
in ctest (`gate-licenses`, and the planted fixtures `gate-licenses-*` in
`tests/gates/licenses/`) and in the gates CI job. The sources are in
`tools/gates/licenses-gate.{hxx,cc}`, and the unit tests are in
`tests/unit/tools-licenses-gate-test.cc`.

The gate reads only committed files, so it needs no network and no Conan. The
graph in `licenses/conan-graph.txt` is produced by Conan once, by the command
below, and committed.

## Files

| File | Content |
|---|---|
| `conanfile.py` | The direct requirements: `self.requires` and `self.test_requires` calls with a string literal. |
| `conanfile.txt` | Read only when it exists. Not used by this repository. |
| `licenses/allowlist.txt` | SPDX identifiers accepted for every record `use`. |
| `licenses/allowlist-test.txt` | SPDX identifiers accepted only for records whose `use` is `test` or `data`. |
| `licenses/third-party.txt` | One record per component (format below). |
| `licenses/conan-graph.txt` | The Conan graph for every profile in `conan/profiles/` and the default profile, Debug and Release (format below). |
| `licenses/<LicenseRef-...>.txt` | The verbatim text of a `LicenseRef-` term, when one is accepted (see the LicenseRef section). |
| `docs/THIRD-PARTY-NOTICES.md` | The licence text of each component that ships: one `## <name>` entry per record with use `link` (see "Notices"). |
| `bindings/rust/Cargo.lock` | The Rust workspace. Each locked registry crate (a package with a `source`) needs a record. The workspace members are path packages and need none. |

## Direct requirements

The gate reads `conanfile.py` with its own scanner (no Python is run). It skips
comments and string literals, finds every `self.requires`, `self.test_requires`
and `self.tool_requires` token followed by `(`, and reads the argument up to the
matching `)`. The argument must be one plain string literal such as
`"fmt/12.2.1"`: no prefix, no backslash, no second argument, no implicit
concatenation, and no variable. Any other form fails and names the line, with
the call name as written in the source (`self.tool_requires`, for example):

- `self.requires argument must be one plain string literal`
- `self.requires must be called with parentheses`
- `self.requires call is not closed: missing parenthesis or unterminated string`
- `unterminated string literal in conanfile.py`
- `requirement needs name/version` (the literal must be `name/version` with an exact version)

A requirement inside an `if` branch is still a direct requirement. It must
appear with the same version in at least one profile's graph line, so a
requirement that exists only on Windows is checked against the Windows profiles.
A `self.tool_requires` requirement must appear as a `tool:name/version` token in
at least one profile's graph line. The same pin without the `tool:` prefix does
not count, because it names a host package.

`conanfile.txt` is read only when the file exists, under the same rule.

## Graph

`licenses/conan-graph.txt` has one line per profile and build type:

```
profile BuildType name/version name/version ...
```

The default profile is written as `default`. A package of the host context is
written as `name/version`. A package of the build context (a Conan tool
requirement) is written as `tool:name/version`. The gate checks that each
`name/version` pin has a record (below) and that each direct requirement
appears in some line; a `self.tool_requires` requirement is looked up among the
`tool:` tokens. The other `tool:` tokens are validated for shape only, because
build-context packages have no record (see "What the gate does not cover").

Every profile in `conan/profiles/` needs a Debug line and a Release line, and
the `default` profile needs both as well.

### Regenerating the graph

Run from the repository root, with `conan` 2.30.0 and `jq` on the PATH. The
options are the ones CI passes to `conan install` (`-s build_type=B` and
`-s compiler.cppstd=20`); `-pr:h` selects the profile, and `graph info` only
resolves the graph, so `--build=missing` is not needed. The output replaces the
file:

```
{
  for p in $(ls conan/profiles); do
    for b in Debug Release; do
      conan graph info . -pr:h="conan/profiles/$p" -s build_type=$b -s compiler.cppstd=20 --format=json 2>/dev/null \
        | jq -r --arg p "$p" --arg b "$b" '[$p, $b] + ([.graph.nodes[] | select(.recipe != "Consumer") | (if .context == "build" then "tool:" else "" end) + "\(.name)/\(.version)"] | unique) | join(" ")'
    done
  done
  for b in Debug Release; do
    conan graph info . -s build_type=$b -s compiler.cppstd=20 --format=json 2>/dev/null \
      | jq -r --arg p default --arg b "$b" '[$p, $b] + ([.graph.nodes[] | select(.recipe != "Consumer") | (if .context == "build" then "tool:" else "" end) + "\(.name)/\(.version)"] | unique) | join(" ")'
  done
} > licenses/conan-graph.txt
```

The `default` lines use the profile that Conan detects on the machine that
regenerates them, as CI does on its runners. Regenerate them on the same kind of
machine as the rest of the file, and check the diff.

The `WARN: There are some error(s) in the graph: Missing packages` message that
`graph info` prints is expected: binaries are not built here, and the exit code
is 0.

### Build-context packages that are not recorded

The packages below are Conan build-context (tool) requirements. The rule is
that a package of the build context is a tool of the build, not code the
product links or the tests run, so it is written with the `tool:` prefix and
has no record.

The regeneration command marks a node with the `tool:` prefix when its Conan
`context` is `build`. The gate reads only the marker, so a new tool requirement
needs no entry in a list of names. It does need its `self.tool_requires` line in
`conanfile.py` and a regenerated graph that carries its `tool:` token.

Every profile and build type:

- `cmake/4.5.0`
- `meson/1.10.2`
- `ninja/1.13.2`
- `pkgconf/2.5.1`

Only the `macos` and `macos-x86_64` profiles, Debug and Release:

- `autoconf/2.71`
- `automake/1.16.5`
- `gettext/0.22.5`
- `libiconv/1.17`
- `m4/1.4.19`

Only the Windows profiles (`windows-msvc`, `windows-msvc-arm64`,
`windows-clang-cl` and `mingw-x86_64`), Debug and Release, because the Windows
branch of `conanfile.py` requests SPIR-V tools for `spirv-val`:

- `spirv-tools/1.4.357.0`
- `spirv-headers/1.4.357.0`

These come from the Conan recipes of the host packages, not from the
repository. The rule is the 2026-12-15 owner decision on host build and test
tools (see "What the gate does not cover").

## Records

A record is one line with six fields separated by `|`:

```
name | version | license | use | location | source
```

- `name` and `version` are the component's name and version. For a Conan
  package, the name is the Conan name and the version is the exact pin in
  `conanfile.py` or in the graph.
- `license` is an SPDX identifier, or a `LicenseRef-` term whose text is in
  `licenses/`. Several terms joined by ` AND ` all count, for a component whose
  files carry more than one license. ` OR ` is not accepted: where a component
  offers a choice, the record names the license we use (see "Elected licenses").
- `use` is where the component is used: `link` (in a shipped library), `build`
  (a build-only component), `test` (test code only) or `data` (a data file).
- `location` is `conan` for a Conan package, the path of the lock file for a
  Cargo crate, or a repository path for vendored data. A file or a directory can
  be named; a directory covers every file under it.
- `source` is an `https://` URL of the license text, or of the archive that
  contains it.

The gate fails when:

- A record does not have six non-empty fields, or its `use` is not one of the four above.
- A license term is in neither `licenses/allowlist.txt` nor
  `licenses/allowlist-test.txt`. The message names the record and the term.
- A license term is accepted only for tests (in `licenses/allowlist-test.txt`)
  and the record's `use` is `link` or `build`. The message is
  `<name>: license <term> is accepted only in records with use test or data`.
- A `LicenseRef-` term has no file `licenses/<term>.txt`.
- A record's `source` is not an `https://` URL, or its `location` does not exist.
- A Conan package in the graph, or a locked Cargo crate, has no record with the
  same name and version. A record for a name the graph or the lock does not
  contain is also reported.
- A direct requirement is missing from the graph, or a `self.tool_requires`
  requirement has no `tool:` token in the graph. A profile in `conan/profiles/`
  with no Debug or no Release line also fails.
- A file under `tests/data/` has no record that covers it.
- A record with use `link` has no `## <name>` heading in `docs/THIRD-PARTY-NOTICES.md`.

## Notices

`docs/THIRD-PARTY-NOTICES.md` quotes the licence text of every component that
ships. The gate maps a record to its entry by name: every record with use
`link` needs a heading `## <name>` in that file, where `<name>` is the record's
name exactly (`sdl`, `fmt`, `tl-expected`, and so on). The match is exact, so a
heading `## Fmt`, `### fmt` or `## fmt library` does not count. Other headings
may exist. Records with use `test` or `data` need no entry.

The notices file must exist; a missing file is an unreadable file error.

## System libraries

A library that the program loads at run time from the operating system, and does not ship, has no record. Examples are ICU, which the locale module loads with `dlopen` on Linux and as `icu.dll` on Windows. The gate reads `conanfile.py` and the committed files only, and such a library is in neither. A change that ships, vendors or links one of them at build time needs a record with use `link` and an entry in `docs/THIRD-PARTY-NOTICES.md`.

The font discovery module of `nacar::text` is another example. On Linux it loads `libfontconfig.so.1` with `dlopen` and resolves its functions with `dlsym`. fontconfig is not shipped, vendored or linked, so it has no record. If the module ever links fontconfig at build time, a record with use `link` is needed.

## X.Org headers (`xorg`)

The record `xorg` covers the X11 headers that SDL 3.4.22's X11 objects reach in
the Release Conan build on the build machine (Arch Linux). Its `use` is `link`:
the headers are compiled into SDL, which ships. nacar neither links nor ships
the X.Org libraries, which SDL loads with `dlopen`. The header list with its
package is in `docs/THIRD-PARTY-NOTICES.md`, section `xorg`.

Record: `MIT AND MIT-open-group AND X11 AND HPND AND HPND-sell-variant AND
LicenseRef-nacar-SGI-HPND`.

Measurement. The compiler dependency files (`*.o.d`) of all 236 objects of
`SDL3-static.dir` in the Release build list 46 X11 headers and no xcb header.
`cc -M`, with the same defines, include paths and `cmake_pch.h`, run on the 26
X11 sources (`src/video/x11/*.c`, `src/events/SDL_events.c`,
`src/core/linux/SDL_fcitx.c`), gives the same 46. The package that owns each
header is taken from `pacman -Qo`.

Classification. Each header's notice is matched with the SPDX matching
guidelines and with the equivalent-words list of `spdx/license-list-XML`
(`equivalentwords.txt` at commit `436bd32cf774db16fcd3e9e38aa02b3e42cba67a`,
the last change to that file). A licence is matched when its paragraphs,
from the permission paragraph to the disclaimer, match one template in full. Trailing text after the matched licence
is attribution when every trailing paragraph starts with `Author:` or
`Authors:`; any other trailing text is extra text and not a match. Guideline
B.13.2 says to ignore text after the obvious end of a licence that is not
licence text, and B.11 says to ignore copyright notices. B.13 does not name
author lines, so they are treated like copyright notices. Five notices end with
such a line: `randr.h` and `render.h` (`HPND-sell-variant`), `Xrandr.h` and
`Xrender.h` (`HPND-sell-variant`), and `Xge.h` (`MIT`). The base identifier is
recorded for each.

| Term | Headers |
|---|---|
| `MIT` | `X11/extensions/Xfixes.h` (libxfixes), `X11/extensions/xfixeswire.h` (xorgproto), `X11/extensions/XI2.h` (xorgproto), `X11/extensions/XInput2.h` (libxi), `X11/extensions/Xge.h` (libxext, attribution line) |
| `MIT-open-group` | 26 headers: `X11/Xlib.h`, `X11/Xlibint.h`, `X11/Xutil.h`, `X11/Xresource.h`, `X11/cursorfont.h`, `X11/X.h`, `X11/Xproto.h`, `X11/Xprotostr.h`, `X11/Xmd.h`, `X11/Xosdefs.h`, `X11/Xfuncs.h`, `X11/Xfuncproto.h`, `X11/Xthreads.h`, `X11/keysym.h`, `X11/keysymdef.h`, `X11/extensions/Xext.h`, `X11/extensions/shape.h`, `X11/extensions/shapeconst.h`, `X11/extensions/shm.h`, `X11/extensions/XShm.h`, `X11/extensions/sync.h`, `X11/extensions/syncconst.h`, `X11/extensions/XI.h`, `X11/extensions/XInput.h`, `X11/extensions/XTest.h`, `X11/extensions/xtestconst.h` |
| `X11` | `X11/extensions/dbe.h`, `X11/extensions/Xdbe.h`, `X11/extensions/saver.h`, `X11/extensions/scrnsaver.h` |
| `HPND` | `X11/X.h`, `X11/Xmd.h`, `X11/Xproto.h`, `X11/Xprotostr.h`, `X11/Xresource.h`, `X11/Xutil.h`, `X11/keysym.h`, `X11/keysymdef.h`, `X11/extensions/sync.h`, `X11/extensions/syncconst.h`, `X11/extensions/XI.h`, `X11/extensions/XInput.h` |
| `HPND-sell-variant` | `X11/XlibConf.h`, `X11/Xcursor/Xcursor.h`, `X11/extensions/Xfixes.h`, `X11/extensions/xfixeswire.h`, `X11/extensions/randr.h` (attribution line), `X11/extensions/render.h` (attribution line), `X11/extensions/Xrandr.h` (attribution line), `X11/extensions/Xrender.h` (attribution line) |
| `LicenseRef-nacar-SGI-HPND` | `X11/extensions/XKB.h`, `X11/extensions/XKBstr.h`, `X11/XKBlib.h` |

`X11/Xdefs.h` contributes no term. It is declarations only, no object code, not distributed; notice has no grant sentence (XFree86 1999).
The header holds
include guards, `#include <X11/Xmd.h>` under `_XSERVER64` (not defined by the
SDL build, so not included), and typedefs. A translation unit that contains
only `#include <X11/Xdefs.h>`, compiled with the Release SDL flags, has no
symbols (its symbol table holds only the null and file entries), and
`size -A` reports `.text`, `.data` and `.bss` at 0; it has no `.rodata` section.
Its notice is quoted in full in `docs/THIRD-PARTY-NOTICES.md`. No allowlist id
is added for it, and no grant-less licence is recorded.

`X11/Xatom.h` has no notice. It is a generated file: include guards, a comment
that says so, and 70 atom-name macros. It contributes no term.

Notice texts that are not in the record. Four texts are in `COPYING` files of
the packages, and none is compiled into SDL or shipped. The Tektronix and SGI
texts are in no measured header. The XFree86 block is in `X11/Xdefs.h`, which
holds declarations only:

- the Tektronix Xcms notice of libX11's `COPYING` (lines 136 to 170). It is in
  libX11's Xcms source, which is not a measured header;
- `COPYING-glproto` (SGI Free Software License B, SPDX `SGI-B-2.0`). No GL header
  is reached by SDL's X11 objects;
- the XFree86 block of `COPYING-fontsproto` (line 69) and of `COPYING-x11proto`
  (line 91). Its only copy in a measured header is `X11/Xdefs.h`, which is
  declarations only, as stated above.

## Allowlists

The licenses accepted for every record are in `licenses/allowlist.txt`. A
second list, `licenses/allowlist-test.txt`, holds the licenses accepted only in
records with `use` `test` or `data`, never `link` or `build`. A license in that
list used by a shipped component fails the gate.

### `licenses/allowlist.txt`

This is proposal section 23 (`propuesta-nacar-v2-cpp.md`, the allowlist of
"MIT, BSD-2/3, zlib, BSL-1.0, ISC, Apache-2.0, FTL, Unicode-3.0, CC0, dominio
publico y OFL"), mapped to SPDX identifiers:

| Section 23 | SPDX identifier |
|---|---|
| MIT | `MIT` |
| BSD-2 | `BSD-2-Clause` |
| BSD-3 | `BSD-3-Clause` |
| zlib | `Zlib` |
| BSL-1.0 | `BSL-1.0` |
| ISC | `ISC` |
| Apache-2.0 | `Apache-2.0` |
| FTL | `FTL` |
| Unicode-3.0 | `Unicode-3.0` |
| CC0 | `CC0-1.0` |
| dominio publico | `LicenseRef-Public-Domain` |
| OFL (fonts) | `OFL-1.1` |

Entries that are not in the table above:

- `MIT-Modern-Variant`: HarfBuzz 15.0.0 (`COPYING`), recorded under the
  `MIT ("Old MIT")` row of section 23. The HarfBuzz `COPYING` text matches the
  SPDX `MIT-Modern-Variant` text under the matching guidelines (see below),
  apart from the copyright holder placeholders, so the record uses that
  identifier.
- `LicenseRef-utf8proc-unicode-data-1991-2007`: the utf8proc Unicode data notice
  (`LICENSE.md` of v2.12.0). Accepted by owner decision 1 of 2026-12-15 (not by
  section 23). Its text is `licenses/LicenseRef-utf8proc-unicode-data-1991-2007.txt`.
  It is not recorded as `Unicode-DFS-2015`: the provisos (a) and (b) of the
  notice differ in wording from the SPDX text ("the above copyright notice(s)
  and this permission notice" in place of "this copyright and permission
  notice"), and the SPDX matching guidelines do not match a wording difference.
  Compared with the SPDX text of `Unicode-DFS-2015`, provisos (a) and (b) say
  "this copyright and permission notice" there and "the above copyright
  notice(s) and this permission notice" in the utf8proc notice.

- `MIT-open-group`, `X11`, `HPND`, `HPND-sell-variant`: the notices of the X.Org
  headers in the record `xorg` (`licenses/third-party.txt`). The headers and
  the term of each are in "X.Org headers (`xorg`)" below. Auditor decision of 2026-12-16 under the section 23 MIT row, taken under the owner's standing instruction of 2026-12-16 to apply the recommended option.
- `LicenseRef-nacar-SGI-HPND`: the Silicon Graphics notice of
  `X11/extensions/XKB.h`, `X11/extensions/XKBstr.h` and `X11/XKBlib.h`, whose
  verbatim text is `licenses/LicenseRef-nacar-SGI-HPND.txt`. No SPDX identifier
  matches it: the SGI text says "makes no representation about the suitability"
  (singular) and "without any express or implied warranty", and the SPDX `HPND`
  template (`src/HPND.xml` line 34, spdx/license-list-XML at 4103e93) has the
  literal "makes no representations about the suitability" and no "any" before
  "express". The text is in the HPND family. Auditor decision of 2026-12-16 under the section 23 MIT row, taken under the owner's standing instruction of 2026-12-16 to apply the recommended option.

The HPND family (`HPND`, `HPND-sell-variant`, `HPND-doc`, `HPND-doc-sell`,
`HPND-X11`) is accepted as MIT-family. Its name clause forbids using the names
"in advertising or publicity pertaining to distribution of the software without
specific, written prior permission". That is non-endorsement, the same as the
`BSD-3-Clause` clause already allowlisted. It imposes no acknowledgement duty,
where the BSD-4 advertising clause does. Only `HPND` and `HPND-sell-variant`
are allowlisted now, because the measured headers need only those. Auditor decision of 2026-12-16 under the section 23 MIT row, taken under the owner's standing instruction of 2026-12-16 to apply the recommended option.

Choices made here:

- SPDX has no identifier for a plain public-domain statement. `Unlicense` is one
  particular dedication text, and `CC0-1.0` is another instrument, so the gate
  uses the SPDX custom form `LicenseRef-Public-Domain`. The text in the record's
  source (the IANA tzdata `LICENSE`) is the definition, stored as
  `licenses/LicenseRef-Public-Domain.txt`.
- OFL is `OFL-1.1`, the current version. `OFL-1.0` is not in the allowlist.
- A license with an exception is written as one term with `WITH`, such as
  `Apache-2.0 WITH LLVM-exception`. No such term is allowlisted yet, because no
  recorded component uses one.

### `licenses/allowlist-test.txt`

| Term | Accepted for | Cited decision |
|---|---|---|
| `Bitstream-Vera` | records with `use` `test` or `data` | Auditor decision of 2026-12-15, confirmed under the owner's standing instruction of 2026-12-16 to apply the recommended option. |

The Bitstream Vera license covers the DejaVu Sans font subset used by the font
tests (`tests/data/fonts`, `NacarTestSans`). The font is test data, is not
shipped, and is not replaced, because other branches depend on its checksums.

### LicenseRef texts

A `LicenseRef-` term is accepted only when its text is committed as
`licenses/<term>.txt`. The gate checks that the file exists. The committed
texts are verbatim copies of the upstream notices, so the text can be compared
with the SPDX matching guidelines.

## Elected licenses

A component that offers a choice gets the license we use, which must be in the
allowlist. The record names that license; the source column leads to the text.

| Component | Offered | Recorded as |
|---|---|---|
| fast_float 8.4.0 | Apache-2.0 OR MIT OR BSL-1.0 | `MIT` |
| Rust crates with `MIT OR Apache-2.0` | either | `MIT` |

## Data licenses

| Data | License | Source |
|---|---|---|
| `tests/data/json-test-suite` (JSONTestSuite) | MIT | upstream `LICENSE` |
| `tests/data/unicode` (GraphemeBreakTest) | Unicode-3.0 | the Unicode License v3 |
| `tests/data/fonts` (NacarTestSans, DejaVu Sans subset) | Bitstream-Vera (test list) | DejaVu `LICENSE` at version_2_37 |
| `src/base/time/tzdata/bundle.bin` (IANA tzdata) | public domain | the tzdata `LICENSE` |
| `src/base/time/tzdata/windows-zones.hxx` (CLDR windowsZones) | Unicode-3.0 | CLDR release-49 `LICENSE` |

## Adding a dependency

A branch that adds a dependency updates four things, in this order:

1. `conanfile.py`: add `self.requires("name/version")` (or `self.test_requires`,
   or `self.tool_requires` for a build tool) with the exact pin, as one plain
   string literal, inside the `if` branch that needs it, if any.
2. `licenses/conan-graph.txt`: regenerate it with the command in "Regenerating
   the graph", and commit the whole file. A package that the build context
   brings in appears with the `tool:` prefix and needs no record. A
   `self.tool_requires` line needs its `tool:` token in this file.
3. The licence: read it in the upstream source. Take the archive that
   `conandata.yml` names, check its `sha256`, and read the license file in it;
   or read the file at the upstream tag. Check the text against the SPDX
   identifier (matching guidelines below).
4. `licenses/third-party.txt`: add the record with the name, the version, the
   license, the `use`, `conan` as location, and the URL of the license text. If
   the license is not in `licenses/allowlist.txt` (or `allowlist-test.txt` for a
   test-only component), the change waits for an owner decision; it does not add
   the term itself.
5. For a `link` record, `docs/THIRD-PARTY-NOTICES.md`: add the `## <name>` entry
   in the format of the existing ones (files, shipped, licence), with the licence
   text copied verbatim from the package's own file, and the file and tag it
   comes from.

Then run `ctest --test-dir <build> -R gate-licenses` and `nacar-gate licenses .`.

The SPDX matching guidelines are at
https://spdx.github.io/spdx-spec/v2.3.1/license-matching-guidelines-and-templates/.
Copyright lines and years, whitespace, capitalization and the optional text do
not decide a match. Any other wording difference is not a match.

Example: `tomlplusplus/3.5.1` is not added by this branch. The branch that adds
it must do steps 1 to 4 above with that pin, and must read its license from the
upstream archive of the local recipe it uses.

## What the gate does not cover

Owner decision of 2026-12-15: Wine, shellcheck and other host build and test
tools are outside the licences gate. They are not recorded, and their absence
from `licenses/third-party.txt` is not a failure. This includes the compilers,
CMake, Ninja, Meson, pkgconf and Conan on the developer machine, the LLVM tools
of the gates job, clang-format and clang-tidy, the llvm-mingw toolchain,
appimagetool, rustup, the Android SDK and the emulator, and Wine. The
build-context packages listed in "Build-context packages that are not recorded"
follow the same rule.

Other limits:

- The fuzz seed corpus, except for the copy of a JSONTestSuite file that is
  recorded by its path. The other seeds are written for this repository.
- Whether `licenses/conan-graph.txt` still matches a fresh resolution. Conan
  resolves a version range from the remote when it is not cached, so a fresh
  resolution can differ from the committed graph. Regenerate the graph when the
  graph changes, and compare it with a fresh resolution when a profile or a
  version range changes.
