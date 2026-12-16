# 0020. Flex layout with Yoga 3

Status: Accepted, 2026-12-15 (owner).

## Context

The proposal chooses Yoga 3 for flex layout. §5.1 puts it in layer L4 (scene:
"Propio + Yoga 3 (MIT, C++20)"). §10 repeats it: Yoga 3 is the flex engine,
grid waits for Yoga or is written by nacar, and the vocabulary is `Row`,
`Column`, `Grid`, `Stack`, `Wrap`, `Scroll` and `List`, with `padding`, `gap`,
`align`, `justify`, `grow` and `inset`, and no `margin`. §10 also sets three size
classes and two input modes. This record covers Appendix C 0012.

On `wave3` there is no layout code. `conanfile.txt` does not list Yoga, and
`src/` has no layout module. The layout module is on branch `layout-yoga`, five
commits ahead of `wave3`, and it is not merged into `wave3` or `integration`. The
facts below about the module come from that branch. They are marked as such. The
decision holds whether or not the branch merges.

Facts from branch `layout-yoga`:

- `conanfile.txt` requires `yoga/3.2.0` from Conan Center. The Yoga license is
  MIT. Its `LICENSE` file says "MIT License, Copyright (c) Facebook, Inc. and its
  affiliates" (https://github.com/facebook/yoga/blob/main/LICENSE, fetched).
- `src/layout/CMakeLists.txt` builds `nacar::layout` from `input-check.cc`,
  `yoga-style.cc` and `layout-tree.cc`. It depends on `nacar::base-error` and on
  `yoga::yoga`, so Yoga is a private dependency of the library.
- The public headers are `include/nacar/layout/{layout-errors,layout-tree,measure,style}.hxx`.
  None of them includes a Yoga header. They include only standard headers,
  `nacar/base/error/` and other `nacar/layout/` headers.
- `docs/reference/layout.md` (122 lines) describes the API. The main points are
  summarised in Decision and Consequences.

## Decision

- Flex layout is computed by Yoga, through a nacar module named `layout`. Yoga is
  linked privately and does not appear in a public header. Its version is pinned
  in `conanfile.txt` (3.2.0 on the branch).
- The public API has these parts, as the branch defines them:
  - `LayoutTree` owns its nodes. Callers hold `NodeId` values with a slot and a
    generation, not pointers. A node has at most one parent. Removing a node
    removes its subtree, and the old ids become invalid.
  - Every operation returns `Result<T>`. Errors are the `layout_errors`
    definitions with codes `layout.*`.
  - `Style` is a plain struct whose defaults equal Yoga's. `setStyle` validates
    the whole struct before it changes the node.
  - A leaf node takes a measure function. A node with a measure function has no
    children.
  - `compute` lays out a tree whose root has no parent. Results are rounded to the
    device pixel grid of `pointScale`.
- Grid is not decided here. Yoga 3.2.0 has no grid API (`docs/reference/layout.md`,
  Unsupported). The proposal's fallback, a nacar grid on the same protocol, stays
  open for F1 (§10).
- `margin` is removed from layout, as proposal §10 says ("sin `margin`"). Owner
  decision, 2026-12-15. The branch `layout-yoga`'s `style.hxx` still has
  `Edges<Length> margin` (line 128). Its removal is a later task and is not part
  of this record.

## Consequences

- Yoga defines the frame and the rounding contract of the layout. Text shaping and
  line breaking are not in this module (`docs/reference/layout.md`, Text layout).
  A measure function supplies the size of a text leaf. ADR 0010 covers the
  paragraph layout.
- Yoga is a third-party dependency under the MIT licence, which §23 allows (see
  [ADR 0014](0014-mit-licence.md)).
- The tests on the branch are fixtures ported from Yoga 3.2.0, plus error and
  rounding tests (branch commit 8621215).
- Until the branch merges, `wave3` has no layout code and no layout gate. The
  §5.1 layer L4 has no module on `wave3`.
- Where the proposal and the branch differ:
  - §10 forbids `margin`. The branch has it.
  - §5.3 does not list `nacar::layout` among the core targets. The branch names the
    target `nacar::layout`.
  - §10 lists size classes (`compact`, `medium`, `expanded`) and input modes
    (`touch`, `pointer`). The branch has neither (no matches in its `include/`,
    `src/` or `docs/reference/`).
  - §10 says grid is Yoga's, if Yoga has it by F1, and nacar's otherwise. The
    branch documents that Yoga 3.2.0 has no grid, and it does not state the status
    of the Yoga pull requests (`docs/reference/layout.md` says it did not confirm
    them).

## Alternatives

- Writing a flex engine in nacar. The proposal chooses Yoga for L4 (§5.1). This
  record does not change that choice.
- A grid in nacar now. Not decided (see Decision).

## Sources

- Proposal §5.1 (L4), §5.3, §10, §23, §26 (F1), Appendix B, Appendix C 0012.
- Branch `layout-yoga` (not merged): `conanfile.txt`, `src/layout/CMakeLists.txt`,
  `include/nacar/layout/`, `docs/reference/layout.md`, commit 8621215.
- Yoga license: https://github.com/facebook/yoga/blob/main/LICENSE (fetched).
- Yoga 3.0 announcement, cited by the proposal in Appendix D:
  https://www.yogalayout.dev/blog/announcing-yoga-3.0 (not fetched for this record).
- Grid pull requests, as the branch's reference names them: facebook/yoga #1865,
  react-native #55665, react/yoga #1923. Their status was not confirmed for this
  record.
