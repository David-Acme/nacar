# 0028. Components: framework behaviours and templates copied into the app

Status: Accepted, 2026-12-15 (owner). Draft from proposal §13, §19.1, §19.3, §21, §24.1, §24.2 and §28 (decision 7, approved by the owner on 2026-12-14). Numbering: proposal Appendix C calls this topic 0020; this repository numbers it 0028 in writing order.

## Context

Proposal §13 describes the problem. A closed component library forces the developer to fight its style. Building every component from scratch means reimplementing focus, keyboard and accessibility. The developer should control every design and keep the quality.

The proposal chooses the "behaviour plus own template" model, which it adapts from shadcn. Four layers:

- primitives (framework): `Rect`, `Text`, `Image`, `Icon`, `Path`, `Shader`;
- behaviours (framework): `Pressable`, `Toggle`, `Slider`, `TextEdit`, `Select`, `Dialog`, `Menu`, `Tabs`, `FocusScope`, `Draggable`, `Scrollable`, `Form`;
- templates (the app's own copies): `Button`, `Switch`, `Field`, `Sheet`, `Toast` and others;
- theme (the app's tokens).

The owner approved this in §28, decision 7: "plantillas copiadas a la app (`nacar add`), con los behaviours en el framework". §13 says the proposal found no precedent in C++ or Qt. It names outside precedents in Flutter (dashcn, bricolage-ui and fcnui).

The repository has no component code and no `registry/` folder. §24.1 plans `registry/templates/` and `registry/themes/`.

Alternatives the proposal discusses: a closed component library (rejected in §13, for the style problem) and building everything from scratch (rejected in §13, for the cost of accessibility and focus).

## Decision

1. Layers. The four layers of §13 hold: primitives, behaviours, templates and theme.
2. Behaviours belong to the framework. A behaviour is a state machine without style. It handles keyboard, focus, accessibility and gestures. It is versioned and tested. §13 lists twelve behaviours. The list is the starting set.
3. State protocol. A behaviour exposes its state: `pressed`, `hovered`, `focusVisible`, `disabled`, `checked` and `role`. The template decides the look from that state (§13, the `ButtonStyle` comparison in SwiftUI).
4. Copy. `nacar add <name>` copies the template's `.nac` source into the app. The default place is `src/shared/views/` (§13, §24.2). The copy is app code. The developer edits it, and so does an agent (§13, §21).
5. Lock and diff. `nacar.lock` records which template was copied and from which version. `nacar diff <name>` shows the difference between upstream and the copy. `nacar add` resolves dependencies: `select` brings `popover` (§13).
6. Template contents. Each template ships a `preview`, a test and a documentation page (§13). A new component also ships a golden image and an accessibility snapshot (§19.3, item 5).
7. Theme. The default theme is `nacar-default`, sober and monochrome (§13).
8. No closed library. Templates are copied, not imported (§13). Behaviours are imported from the framework.

## Consequences

- A fix in a behaviour reaches apps with a framework update. A fix in a template reaches an app only through `nacar diff`, and only if the developer applies it.
- Accessibility rules are carried by behaviours, not by each template. A template that changes the visual states can still hide a state. Tests are needed (§19.3).
- Each template adds a preview, a test, a golden image and an accessibility snapshot. The cost is paid per template.
- The copied source is ordinary app code. The app's own rules apply to it (§24.3).

## Open

- Behaviour interfaces. §13 lists the behaviour names and the six state names. It does not define their properties, events or the full state set of each behaviour.
- `nacar.lock` format. §13 names the file and what it records. It does not give a format or a version scheme.
- Upgrades of edited copies. `nacar diff` shows changes. The proposal does not say whether a merge is offered, or what happens when upstream and the app both changed the same lines.
- Behaviour versioning. The proposal does not say how behaviour versions are numbered or what a breaking change is.
- Source of templates. The proposal does not say whether `nacar add` reads from the framework's `registry/` folder in the repository, or from a remote index.
- Dependency rules. `select` brings `popover` (§13). The proposal does not say how dependency cycles are handled.
- Scope of the 1.0 registry. §13 lists the components for 1.0. Whether all of them ship in 1.0 is a scope decision for the owner.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §13, §19.1, §19.3, §21, §24.1, §24.2, §24.3, §28 (decision 7).
- Repository: the top-level listing of this worktree has no `registry/` folder (checked with `ls`).
- shadcn/ui documentation, cited in §13 as the model: https://ui.shadcn.com/docs
- Related ADRs: [0025](0025-render-primitives.md) (primitives), [0027](0027-icons-svg-to-atlas.md) (icons), [0023](0023-state-contract-and-actions.md) (actions).
