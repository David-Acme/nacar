# Licenses gate

`nacar-gate licenses <root>` checks that every third-party component the build
or the tests use is under a license in the allowlist of proposal section 23. The
gate runs in ctest (`gate-licenses`, and the planted fixtures `gate-licenses-*`
in `tests/gates/licenses/`) and in the gates CI job. The sources are in
`tools/gates/licenses-gate.{hxx,cc}`, and the unit tests are in
`tests/unit/tools-licenses-gate-test.cc`.

The gate reads only committed files, so it needs no network and no Conan.

## Files

| File | Content |
|---|---|
| `licenses/allowlist.txt` | One SPDX identifier per line: the licenses that may be used. |
| `licenses/third-party.txt` | One record per component (format below). |
| `licenses/conan-graph.txt` | The Conan graph for every profile in `conan/profiles/`, Debug and Release: one line per profile and build type, listing the `name/version` pairs of the graph. |
| `conanfile.txt` | The direct requirements. The graph must list each of them with the same version. |
| `tests/abi/rust/Cargo.lock` | The Rust crates of the ABI test. Each locked crate needs a record. |

## Records

A record is one line with six fields separated by `|`:

```
name | version | license | use | location | source
```

- `name` and `version` are the component's name and version. For a Conan
  package, the name is the Conan name and the version is the one in
  `conanfile.txt` or the graph.
- `license` is an SPDX identifier from the allowlist. Several identifiers
  joined by ` AND ` all count, for a component whose files carry more than one
  license. ` OR ` is not accepted: where a component offers a choice, the record
  names the license we use (see the elections below).
- `use` is where the component is used: `link` (in a shipped library), `build`
  (a build-only tool), `test` (test code only) or `data` (a data file).
- `location` is `conan` for a Conan package, the path of the lock file for a
  Cargo crate, or a repository path for vendored data. A file or a directory can
  be named; a directory covers every file under it.
- `source` is an `https://` URL of the license text, or of the archive that
  contains it.

The gate fails when:

- A record has not six non-empty fields, or its `use` is not one of the four above.
- A license term is not in the allowlist. The message names the record and the term.
- A record's `source` is not an `https://` URL, or its `location` does not exist.
- A Conan package in the graph, or a locked Cargo crate, has no record with the
  same name and version. A record for a name the graph or the lock does not
  contain is also reported.
- A requirement of `conanfile.txt` is missing from the graph, or a profile in
  `conan/profiles/` has no Debug or no Release graph.
- A file under `tests/data/` has no record that covers it.

## Allowlist

`licenses/allowlist.txt` is proposal section 23, mapped to SPDX identifiers:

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
| dominio público | `LicenseRef-Public-Domain` |
| OFL (fonts) | `OFL-1.1` |

Choices made here:

- SPDX has no identifier for a plain public-domain statement. `Unlicense` is one
  particular dedication text, and `CC0-1.0` is another instrument, so the gate
  uses the SPDX custom form `LicenseRef-Public-Domain`. The text in the record's
  source (the IANA tzdata `LICENSE`) is the definition.
- OFL is `OFL-1.1`, the current version. `OFL-1.0` is not in the allowlist.
- A license with an exception is written as one term with `WITH`, such as
  `Apache-2.0 WITH LLVM-exception`. No such term is allowlisted yet, because no
  recorded component uses one.

## Elected licenses

A component that offers a choice gets the license we use, which must be in the
allowlist. The record names that license; the source column leads to the text.

| Component | Offered | Recorded as |
|---|---|---|
| fast_float 8.4.0 | Apache-2.0 OR MIT OR BSL-1.0 | `MIT` |
| aho-corasick, memchr (Rust) | Unlicense OR MIT | `MIT` |
| Rust crates with `MIT OR Apache-2.0` | either | `MIT` |
| rustc-hash, cexpr (Rust) | Apache-2.0 OR MIT | `MIT` |
| unicode-ident 1.0.27 | (MIT OR Apache-2.0) AND Unicode-3.0 | `MIT AND Unicode-3.0` |

## Data licenses

| Data | License | Source |
|---|---|---|
| `tests/data/json-test-suite` (JSONTestSuite) | MIT | upstream `LICENSE` |
| `tests/data/unicode` (GraphemeBreakTest) | Unicode-3.0 | the Unicode License v3 |
| `src/base/time/tzdata/bundle.bin` (IANA tzdata) | public domain | the tzdata `LICENSE` |
| `src/base/time/tzdata/windows-zones.hxx` (CLDR windowsZones) | Unicode-3.0 | CLDR release-49 `LICENSE` |

## Adding a dependency

1. Add the requirement to `conanfile.txt`, pinned to an exact version.
2. Regenerate the graph for every profile and both build types. For each
   profile `p` in `conan/profiles/` and each build type `B` (`Debug`, `Release`):

   ```
   conan graph info . -pr:h=conan/profiles/p -s:h build_type=B --format=json
   ```

   Build one line per profile and build type, in profile order: the profile
   name, the build type, then every `name/version` of the nodes that are not the
   consumer (`ref` without `#revision`), sorted. Replace `licenses/conan-graph.txt`
   with the result.
3. Read the component's license in its upstream source: the archive that
   `conandata.yml` in the Conan recipe names, checked against its `sha256`, or
   the file at the upstream tag. Cite the file and the URL in the record.
4. Add a record with the component's name, its version, the license in the
   allowlist, its use, `conan` as location, and the source URL.
5. Run `ctest -R gate-licenses` and `nacar-gate licenses .`.

A license that is not in the allowlist is not added by the change that needs it.
It is an owner decision, and the change waits for it.

## Not covered

The gate covers the Conan graph, the Rust crates of the ABI test, and the data
under `tests/data/` and `src/base/time/tzdata/`. It does not cover:

- Tools that the CI downloads or the developer installs and does not link:
  the LLVM tools of the gates job, the llvm-mingw toolchain, appimagetool,
  rustup and Wine. Wine is LGPL, and section 23 excludes LGPL only when it is
  linked; the gate has no way to tell linked from run-only, so Wine is not
  recorded.
- The fuzz seed corpus, except for the copy of a JSONTestSuite file that is
  recorded by its path. The other seeds are written for this repository.
- Whether `licenses/conan-graph.txt` still matches the live Conan resolution. Conan
  resolves `cmake/[>=3.16]` from the remote when it is not cached, so a fresh
  resolution can differ from the committed graph. Regenerate the graph when the
  graph changes, and compare it with a fresh resolution when a profile or a
  version range changes.
