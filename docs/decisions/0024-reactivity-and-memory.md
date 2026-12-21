# 0024. Reactivity, models and memory layout

Status: Accepted, 2026-12-15 (owner). Draft from proposal §2.2, §9.3 and §22, and from spike S3 (`docs/spikes/s3-lang.md`). Numbering: proposal Appendix C calls this topic 0011; this repository numbers it 0024 in writing order. [0008](0008-nac-bytecode-execution-path.md) already decides part of this topic (see Context). This ADR does not restate that part.

## Context

Proposal §9.3 lists the reactivity and memory rules: a static dependency graph; push-dirty and pull-lazy evaluation, with no glitches and an equality cut-off; one transaction per frame; models with range diffs; `<=>` as one storage; per-component structs and nodes in an arena with generational handles; at most 96 B per node as a target; shared static tables; image and atlas budgets per device class. §9.3 says the rules are "igual que en la v1", and the v1 text is not in the proposal file. So the proposal gives no alternatives for this topic.

Part of the topic is already decided. ADR [0008](0008-nac-bytecode-execution-path.md) says:

- "Bindings are evaluated by dirty propagation in level order, with an equality cut-off. Dependencies are static and fixed at compile time."
- "The memory budget of §9.3 is read as live bytes per node. Capacity and RSS are reported next to it."
- "Repeaters diff keyed rows. Keys must be unique within one model update."

The rest is open for this ADR. Measurements from S3 apply to vector-based storage. S3 §2 reports 71.0 B of live data per node, 116 B of vector capacity and about 160 B of RSS per node. Spike S3 has no arena and no generational handle. Its tests in the archive branch `archive/spike-s3-lang` (`spikes/s3-lang/tests/runtime-test.cc`) include the two-way binding test. A search of that branch's spike code for "glitch", "lazy", "arena", "generation" and "transaction" finds no test of pull-lazy reads or glitches.

S3 §11.5 says "two-way bindings are slot aliasing, not runtime links". A test in the same spike checks that the two-way binding "allocates no slot of its own".

Budgets from proposal §22: at most 96 B per node; zero allocations per frame in steady state; zero work at rest (§2.2, law 1).

## Decision

1. Evaluation model. The proposal's model is push-dirty and pull-lazy, with no glitches and an equality cut-off (§9.3). A change marks its dependents dirty. The order in which dirty bindings are evaluated is the level order of ADR 0008. How pull-lazy reads relate to that order is in Open.
2. Transaction. All changes made in one frame form one transaction, and the frame sees one consistent state (§9.3).
3. Two-way bindings. `<=>` is one storage. Both sides refer to one slot, and no second value exists (§9.3, S3 §11.5).
4. Models. A model change is a range diff (§9.3). Keyed rows keep their identity (ADR 0008, and `model x: Row by id` in ADR 0023).
5. Memory layout. Component state lives in structs, one per component. Nodes live in an arena and are named by generational handles (§9.3). Constant data lives in static tables that are shared (§9.3).
6. Budgets. Decided by the owner on 2026-12-15: the at-most-96 B per node budget counts only the scene node, read as live bytes as ADR 0008 requires. Layout (Yoga) has its own per-node budget, measured and reported separately. The repository has no measured Yoga figure (searched `docs/` on 2026-12-15), so that budget will be measured. Steady-state frames make no allocations (§22). Image and atlas budgets are set per device class (§9.3).

## Consequences

- The arena and the handles have no measurement. S3 measured a vector layout. The arena must be measured before the 96 B budget is claimed.
- Zero allocations per frame needs a test. The spike has no such test.
- Generational handles add a check on each access. Its cost is not measured.
- A model with range diffs needs an output format for changes. ADR 0008 defines move counts from a longest increasing subsequence. The two formats must agree (Open).

## Open

- Pull-lazy and level order. The proposal says push-dirty and pull-lazy. ADR 0008 says dirty propagation in level order. The proposal does not say how a read outside a frame evaluates a dirty binding.
- Transaction boundary. The proposal does not say when a transaction starts and commits. S3 flushes one update at a time (S3 §6.2), not a frame.
- Arena size, handle width and generation width. The proposal gives none of these.
- Capacity. S3 measured 116 B per node of capacity against the 96 B budget. S3 §10 asks for a decision on capacity: reserve it exactly at build time, or restate the budget. The owner decides.
- Image and atlas budgets. §9.3 and §22 require them per device class. The proposal gives no numbers.
- Change format. Range diffs (§9.3) and move counts from a longest increasing subsequence (ADR 0008) are two formats for one job. Choose one, or define how they relate.
- Measurement. Allocations per frame and per-node cost in an arena have not been measured on any platform.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §2.2 (law 1), §9.3, §22, Appendix A (`model` and `LiveModel<Row>`).
- ADR [0008](0008-nac-bytecode-execution-path.md), Decision and Consequences.
- Spike S3: `docs/spikes/s3-lang.md`, sections 2, 4, 6.2, 10, 11.5, 11.7.
- Archive branch `archive/spike-s3-lang`, `spikes/s3-lang/tests/runtime-test.cc` (test name at line 53), read with `git show`.
- ADR [0023](0023-state-contract-and-actions.md) (model keys).
