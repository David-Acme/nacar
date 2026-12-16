# 0014. MIT licence and the dependency licence allowlist

Status: Accepted, 2026-12-15 (owner).

## Context

The proposal fixes the licence of nacar as MIT (proposal §23, "Licencia: MIT";
the title line of the proposal also says MIT). Section 23 also fixes an
allowlist for dependencies, which a gate must check: MIT, BSD-2/3, zlib,
BSL-1.0, ISC, Apache-2.0, FTL, Unicode-3.0, CC0, public domain, and OFL for
fonts. GPL, LGPL, AGPL and MPL are excluded when they are linked. This record
covers Appendix C 0001. It does not record an item of the owner's list in §28,
because §28 has no licence item.

The repository already follows the proposal:

- `LICENSE` is the MIT licence text. `README.md` says the project is MIT (line 5)
  and names the licence in its License section (lines 60 to 62).
- When this record was written, `conanfile.txt` (now `conanfile.py`) listed the
  direct dependencies: tl-expected 1.2.0, fmt 12.2.1,
  utf8proc 2.12.0, fast_float 8.4.0 and yyjson 0.12.0. Catch2 3.16.1 is a test
  requirement only.
- For tl-expected and fast_float, the licence was read from the Conan recipe
  and the package files in the local Conan cache. tl-expected is `CC0-1.0`.
  fast_float is `Apache-2.0 OR MIT OR BSL-1.0`, and its package ships
  `LICENSE-APACHE`, `LICENSE-MIT` and `LICENSE-BOOST`. The licences of fmt,
  utf8proc, yyjson and Catch2 were not read in this check. The proposal lists
  them as MIT, MIT, MIT and BSL-1.0 (§23).
- fast_float is not in the §23 table, but its three licences are all on the
  allowlist.

Two ADRs name licences that are not on the allowlist, or not by the name the
allowlist uses. This record does not resolve them:

- [ADR 0011](0011-accessibility-semantic-tree.md) names libdbus (AFL-2.1 or
  GPL-2.0-or-later), sd-bus (LGPL-2.1-or-later) and at-spi2-core
  (LGPL-2.1-or-later). ADR 0011 leaves the choice open.
- [ADR 0010](0010-paragraph-layout.md) no longer uses ICU for paragraph layout
  (owner decision, 2026-12-15). Its libraries are HarfBuzz, FreeType, SheenBidi,
  libunibreak and utf8proc. The upstream HarfBuzz notice reads "Old MIT", and the
  utf8proc Unicode data notice is the 1991-2007 text. Neither was compared with
  §23 here.

The `licenses` gate of §4.4 does not exist on `wave3`. See
[ADR 0016](0016-rulebook-flags-and-gates.md).

## Decision

- nacar is licensed under the MIT licence (`LICENSE`). The source files and the
  documents in the repository use the same licence.
- A dependency that is linked into a nacar target must have a licence on the
  §23 allowlist. Licences that §23 excludes (GPL, LGPL, AGPL, MPL) are not used
  when the code is linked.
- A new dependency whose licence is not on the allowlist needs its own ADR before
  it is added.
- Until the `licenses` gate exists, a reviewer checks `conanfile.py` and the
  licence file of each new dependency when the dependency is added.
- Tools are outside the allowlist when nacar never links them and never ships
  them. Wine, the runner of the `mingw` test presets, and shellcheck are such tools.
  Owner decision, 2026-12-15.

## Consequences

- One licence covers the code and the direct dependencies listed in
  `conanfile.py`.
- Libraries that are only offered under LGPL or GPL cannot be linked under this
  rule. ADR 0011 must choose a Linux D-Bus route that fits the allowlist, or
  record an exception in a new ADR.
- Only the direct dependencies were checked. The dependencies of those packages
  were not.
- The check is manual until the gate exists. A branch named `licenses-gate`
  exists, but it is not merged into `wave3`.
- The proposal rejects other frameworks on licence grounds (§1 table: AUI is
  MPL-2.0, Qt Quick is LGPL, GPL or commercial, Slint is GPLv3, royalty-free or
  commercial). This record keeps that position.

## Sources

- Proposal §23 (licence and allowlist), §1 (licences of other frameworks),
  Appendix C 0001.
- Repository files: [LICENSE](../../LICENSE), `README.md`, `conanfile.py`.
- Licence fields of the Conan recipes for tl-expected and fast_float, and the
  fast_float package licence files, read on the development machine. No URL.
- MIT licence text, as published by the Open Source Initiative:
  https://opensource.org/license/mit (fetched; the page has the placeholders
  `<YEAR>` and `<COPYRIGHT HOLDER>`).
