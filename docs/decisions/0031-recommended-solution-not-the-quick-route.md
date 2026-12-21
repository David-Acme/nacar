# 0031. The recommended solution, never the quick route

Status: Accepted, 2026-12-16 (owner).

## Context

Several defects found during F1 came from a quick route taken instead of the
recommended solution:

- **Corner coverage in the CPU renderer.** `coverageAt` in `src/render/shape.cc`
  and `deepSpan` in `src/render/paint.cc` picked one corner radius by the
  quadrant of the pixel. The shortcut is exact only while every radius is at
  most half its side. CSS Backgrounds and Borders 3 scales radii only when two
  radii on one side sum past that side, so a single radius of 9 on a 9x9 box is
  valid. The arc of that radius crosses the centre line, and the shortcut
  painted pixels outside it. Mutation testing found it on 2026-12-16 (surviving
  mutants S03 and P25). The GPU rect shader on the `gpu-device` branch copies
  the same shortcut.
- **Unknown locales.** A retry on ICU's `U_USING_DEFAULT_WARNING` looked like a
  cheap way to detect a locale with no data. ICU also returns that warning for
  resources inherited from root, so the retry broke German, Hindi and English
  dates. The fix checks the requested language against ICU's list of available
  locales (commit `bfb891d`).
- **Missing Conan packages.** CMake used to fall back to whatever copy of a
  package the system had. A build then passed on one machine and failed on
  another. Configure now stops when a Conan package is missing
  (`nacar_find_conan_package`, commit `cc58dd6`).
- **A failed layout measure.** Yoga reused a cached 0x0 size after a measure
  callback failed, so the next `compute` reported success with a wrong frame.
  The root cause is in Yoga's cache rules. The fix marks the failed leaf dirty
  after the pass (commit `5ad12c7`), and it does not hide the symptom.

Each quick route cost a second round: find the defect, write the failing test,
fix it at the root and verify it again on every platform.

## Decision

- nacar never takes the quick route. Every change implements the recommended,
  complete and correct solution. Owner decision, 2026-12-16.
- The recommended solution is the one that the governing specification,
  standard or upstream documentation recommends, for example CSS, Unicode, a
  platform SDK or a library's own documentation. When there is none, it is the
  solution that is correct for every input the API accepts. When the
  recommended solution is unclear, research comes first: the specification, the
  upstream source and a search online. The change cites what it followed.
- A quick route is any of these:
  - an approximation that is wrong for an input the API accepts;
  - a case left out without proof that it cannot happen;
  - a symptom hidden instead of its root cause fixed: a retry, a sleep, a
    suppressed warning, a `NOLINT`, an entry in an expected-failures list, a
    looser tolerance or budget, a skipped platform or test, or a fallback to
    whatever the system has;
  - a temporary implementation meant to be replaced later;
  - code copied around a defect instead of fixed where it is shared.
- When the recommended solution does not fit in the current change, the work is
  split and planned. The change says what is still open, and nothing stands in
  for the missing part.
- A quick route found in existing code is a defect. A failing test comes first,
  then the fix at the root.
- Exact fast paths are still expected, because performance is a priority
  (proposal §22). A fast path is exact when it gives the same result
  as the full computation for every input, and tests prove it. A fast path that
  changes any result is a quick route.
- The rule covers people and agents, and it covers code, tests, build scripts,
  CI and documentation. Review rejects a change that takes a quick route.

## Consequences

- A change takes longer to write. It takes fewer rounds to finish, because the
  defects above do not come back as bugs on another platform.
- The definition of done in `RULES.md` gets one review item for this rule.
- Agent briefs carry the rule, and the auditor checks it for every merged
  branch.
- Schedule estimates count the recommended solution, not the quick one.
- The GPU rect shader must take the same corner-coverage fix as the CPU
  renderer before the two are compared again.

## Alternatives

- **Allow a quick route with a debt marker.** A marker such as a `shortcut:`
  comment would record the limit in the code. It is rejected: `RULES.md` bans
  comments in code, and the defects above show that such limits are found by
  testing after the fact, not by reading a marker.
- **Decide case by case.** This is what happened before. The four defects above
  each passed review once.

## Sources

- Owner decision, 2026-12-16.
- CSS Backgrounds and Borders Module Level 3, section 4.5 "Overlapping Curves":
  https://www.w3.org/TR/css-backgrounds-3/#corner-overlap
- Commits `bfb891d`, `cc58dd6` and `5ad12c7` in this repository.
- Yoga 3.2.0 source, `yoga/algorithm/CalculateLayout.cpp` and `Cache.cpp`.
