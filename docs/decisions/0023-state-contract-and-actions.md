# 0023. The `state` contract and actions as `Task<void>`

Status: Proposed, 2026-12-15. Draft from proposal §7.1, §7.7, §9.1, §24.2 and §28. The owner accepts or changes it. Numbering: proposal Appendix C calls this topic 0009; this repository numbers it 0023 in writing order.

## Context

A `state` declares the properties and models that one screen shows, and the actions that change them (proposal §9.1). The compiler generates a header with three things: an abstract class with one virtual function per action, a handle class with getters, setters and models, and `mock()` for tests (§9.1).

The base async layer already exists in this repository. `nacar::Task<T>` is in `include/nacar/base/async/task.hxx`. `TaskScope`, stop tokens and `close()` are described in `docs/reference/base/async.md` and are in `include/nacar/base/async/task-scope.hxx`. The binding from a `state` to a `TaskScope` does not exist. The `.nac` compiler does not exist either. Spike S3 parsed `state` declarations and checked them, with no run-time effect (S3 §5, §9).

Alternatives the proposal discusses:

- Qt's `Q_INVOKABLE` and `QFuture` (Appendix A). The proposal replaces them with `action` as `virtual nacar::Task<void>` and with `Task<T>`.
- C++26 `std::execution::task`. Proposal §7.7 cites P3552R3 and P3941R4 and rejects the design because of the cost of its hops (P3801R0). The proposal uses its own `Task`.
- Two action forms, `Task<void>` and `Task<Result<V>>`. §9.1 rejects this: "una sola forma".

## Decision

1. Generated code. Each `state` produces an abstract class `<Name>Actions` with one pure virtual per action. Each returns `nacar::Task<void>` and takes the state handle first, as in `leave(TalkState& ui)`. It also produces the handle class `<Name>` with getters, setters and models, and `<Name>::mock()` for tests (§9.1).
2. Action return type. An action returns `nacar::Task<void>`, and no other type (§9.1). A synchronous action ends with `co_return;`.
3. Errors stop at the action. A `Task<void>` cannot propagate a `Result`. The proposal says the action boundary must handle the error (§7.7). The action calls `nacar::attempt` to get the whole `Result` (`docs/reference/base/async.md`, section attempt), and writes the outcome into state. The §7.7 example sets `persistFailed` and `toastShown` this way.
4. Parameters. An action with zero or one parameter receives it as is. An action with two or more parameters receives a generated `<Action>Input` struct, filled with designated initializers, as in `create(ui, {.title = …, .startsAt = …})` (§9.1). This rule starts at two parameters. RULES.md starts the parameter-struct rule at three. Generated code follows the stricter rule of §9.1. Hand-written code follows RULES.md.
5. Models. A `model x: Row by id` declaration is required. The key is stable, so that diffs keep selection, scroll position and animations (§9.1). Keys must be unique within one update. The runtime does not check this (S3 §11.7).
6. Threads and cancellation. Actions start on the UI thread's executor (§7.7). Each task belongs to the `TaskScope` of its owning state, so closing the screen cancels its tasks (§7.7, §9.1). A `Task` resumes on the executor where it started (`docs/reference/base/async.md`).
7. Logic. App code implements the actions in C++. `state/` holds the `.nac` contract and the C++ logic that implements it (§24.2).
8. Exceptions. The core, plugins and the C boundary do not throw (§28, decision 1). Templates use `Result`.
9. Rust. State contracts for Rust are part of 1.x (§28, decision 8). In 1.0, the C ABI and bindgen are enough. Nothing in this ADR covers Rust.

## Consequences

- Every action has one shape, so the generator, the tests and `mock()` stay small.
- An action returns no value to its caller. Results reach the UI through state.
- The binding from `state` to `TaskScope` is required and not built. The base types it needs exist.
- The header generator belongs to the compiler (ADR 0022). It is not built.

## Open

- Failure reporting. The proposal shows two state properties for failure (`persistFailed`, `toastShown`) and no general error property. The owner decides whether actions need one.
- Setter behaviour. The proposal does not say whether a generated setter notifies bindings at once, whether it checks the thread, or whether it can run off the UI thread.
- Parameter direction. §8 names `in`, `out` and `inout`. The proposal does not say how they apply to actions.
- Key uniqueness. S3 §11.7 calls it a precondition that the runtime does not check. The proposal does not say whether the generator or the runtime checks it.
- Concurrent actions. The proposal does not say whether a second call to an action waits, cancels or runs in parallel.
- `mock()`. The proposal says it exists and does not describe its contents.
- Rust contracts. Scheduled for 1.x (§28, decision 8). Not designed.

## Sources

- Proposal `propuesta-nacar-v2-cpp.md` (research notes, not in this repository): §7.1, §7.7, §8, §9.1, §24.2, §28 (decisions 1 and 8), Appendix A, Appendix C.
- Repository: `include/nacar/base/async/task.hxx`, `include/nacar/base/async/task-scope.hxx`, `docs/reference/base/async.md`.
- Spike S3: `docs/spikes/s3-lang.md`, sections 5, 9, 11.7.
- `RULES.md`, section Parameters and dependencies.
- ADR [0001](0001-clang-tidy-baseline.md), section `[[nodiscard]]` policy; ADR [0022](0022-nac-syntax-and-types.md).
