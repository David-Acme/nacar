# 0008. One execution path for .nac: bytecode in dev and release

Status: Accepted, 2026-12-15 (owner). Evidence: spike S3, `docs/spikes/s3-lang.md`.

## Context

Proposal §2.1 and §9.2 choose one execution path for `.nac`: bindings compile to
bytecode that runs the same way in development and in release, instead of
generating C++ for release. The alternative, compiling bindings to C++, would add a
second path to test, fuzz and debug, and the proposal records that it "no cambia
ningún presupuesto" (§2.1).

Spike S3 built the subset (parser, checker, bytecode compiler, stack VM, blob
format with a verifier, repeater diff) and measured it against hand-written C++ on
one headless Linux desktop, with the machine under load from other processes:

- A frame that changes 1,000 bindings takes 24 to 38 us. The §9.2 objective is
  below 0.1 ms for "unos miles" of evaluations per frame.
- Live memory is 71 B per node, against the §9.3 budget of 96 B. Capacity brings it
  to 116 B and RSS to about 160 B per node.
- Parsing, checking and compiling a 5,008-line file takes 7 to 18 ms warm and 12 to
  27 ms cold, against the §20 budget of 200 ms for an edit to visible.
- Loading a verified blob of that file takes 0.5 to 1.0 ms, against 12 to 28 ms to
  compile it from source.
- A libFuzzer run found a checker stack overflow on an unbounded operator chain. It
  is fixed, and reruns are clean.

Numbering: the brief for spike S3 assigns this record number 0008. Proposal
Appendix C lists 0008 as "Sintaxis y tipos de `.nac`" and 0010 as "Un solo camino de
ejecución (resultado de S3)". This record keeps 0008 as assigned. The numbers are still to be
reconciled; the owner's acceptance of 2026-12-15 did not decide them.

## Decision

- `.nac` is parsed, type-checked and compiled in development and in release into one
  bytecode, with 8-byte instructions. No C++ is generated for bindings.
- Bindings are evaluated by dirty propagation in level order, with an equality
  cut-off. Dependencies are static and fixed at compile time.
- Repeaters diff keyed rows. Keys must be unique within one model update, a
  precondition the runtime does not check. Move counts come from a longest
  increasing subsequence.
- Precompiled programs (blob format `S3BC`, version 1) are verified before they run:
  indices, stack depth and nesting. A blob may not contain a cyclic binding graph
  until cycle checking is added. That check is a condition for loading blobs from
  outside the build.
- Nesting is bounded at 96 for members, parentheses, ternaries, unary chains and
  binary chains.
- The memory budget of §9.3 is read as live bytes per node. Capacity and RSS are
  reported next to it.
- The language subset is the grammar in `docs/spikes/s3-lang.md`, section 5. It is a
  starting point and is not yet the final syntax of §8.

## Consequences

- The frame target holds for 1,000 changed bindings on the measured desktop. The
  break-even is about 2,600 changed bindings per frame in the headline set and about
  4,200 in the other set. Frames above 1,000 changed bindings are not measured. The
  target on phone-class hardware is not measured, so it is an open risk.
- Live memory meets the 96 B budget. Capacity (116 B) and RSS (about 160 B) do not,
  so capacity has to be reserved more tightly or the budget restated.
- The dev loop is comfortably inside 200 ms for a full recompile of 5,008 lines.
  Incremental compilation is not built and is not needed for that budget.
- Startup from a blob takes about 1 ms for a 5,008-line file. Process startup and
  the 120 ms cold-start budget were not measured.
- Interpreted updates cost about 35 times a hand-written C++ update. Any new hot path
  needs its own measurement.
- Only one path has to be tested, fuzzed and debugged. The fuzz target covers the
  parser, the checker, the compiler and the blob loader. Wiring it into the 60-second
  per-PR lane of §19.1 is still to do.
- Reversing this decision means adding a second path, for example compiling hot
  bindings to C++. It would need a new record, and the trigger would be a measured
  miss of the frame target on target hardware.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (Argus research notes, read only): §2.1
  (bindings row), §8 (`.nac` syntax and "unidades obligatorias"), §9.2 (one execution
  path, "<0.1 ms"), §9.3 (96 B per node), §19.1 (fuzzing lane), §20 (edit to visible,
  200 ms), §21 (80 % KPI), §22 (budgets), §26 (F0, S3), Appendix C (ADR numbering).
- Spike S3 report and raw output: `docs/spikes/s3-lang.md`,
  `docs/spikes/s3-lang-raw.txt`.
- Shi, Casey, Ertl and Gregg, "Virtual Machine Showdown: Stack Versus Registers",
  VEE 2005, and ACM Transactions on Architecture and Code Optimization 4(4), 2008,
  DOI 10.1145/1328195.1328197. Only search excerpts were read, not the full text. The
  register-machine comparison is cited for context only and was not measured here.
