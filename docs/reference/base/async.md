# nacar::base async

Module `base-async`: `include/nacar/base/async/{async-errors,attempt,executor,manual-executor,offload,task,task-scope,thread-pool}.hxx`
and `src/base/async/`. The test helper `nacar::test::run` is in `include/nacar/test/run.hxx`.

## Task

`nacar::Task<T>` is a lazy coroutine that produces a `T`. It does nothing until it is awaited with `co_await`
inside another task, or spawned into a `TaskScope`. A Task is move-only, and its class is marked `[[nodiscard]]`.
A Task destroyed before it starts destroys its frame and parameters without running the body.

`co_await` on a Task that has been moved from is undefined behaviour. Do not await a Task after moving it.

An exception that leaves a coroutine body calls `std::abort()`.

## Result propagation

A task of type `Task<nacar::Result<V>>` is a Result task. Inside a Result task:

- `co_await` on a `Task<Result<U>>` yields `U` when it succeeds. When it fails, the awaiting task ends at that
  point with the same error, and its code after the `co_await` does not run.
- `co_await` on a `Result<U>` value does the same: it yields `U`, or ends the task with the error.
- The error travels up the chain of `co_await`s on Result tasks, so each awaiting task ends with the same error.
  An `attempt` in the chain stops it.

Inside a task that is not a Result task (`Task<int>`, `Task<void>`), `co_await` on a Result task or on a `Result`
value does not compile. The static_assert message names `nacar::attempt`, which is how such a task receives the
Result.

## attempt

`nacar::attempt(Task<Result<V>> task)` returns an awaitable that yields the whole `Result<V>`. An error from the
child does not end the awaiting task: the Result is the value of the `co_await`. This works in any task, Result or
not. The task is taken by value, and a Task is move-only, so pass a named task with `std::move`.

## Offload and scheduler affinity

`offload(executor, function)` returns a `Task<R>`, where `R` is the type `function` returns. `void` is allowed.
Awaiting it posts the call to `executor`, the function runs there, and its result returns to the awaiting task.
A function that returns a reference does not compile: the result is returned by value.

Each task records the executor it runs on: `currentExecutor()` at the moment its body first runs. `currentExecutor()`
returns the executor that is running the current handle on this thread, or `nullptr` when none is. `ManualExecutor`
and `ThreadPool` set it while they run a handle, and nothing else does.

When a child finishes, the awaiting task resumes on its own executor. If the thread that finished the child is
running a different executor, the awaiter is posted to its executor. Otherwise it continues inline on the same
thread.

## TaskScope: stop and close

A `TaskScope` owns the tasks spawned into it. `spawn(executor, task)` takes a `Task<void>`, so wrap a value task
in one. It posts the task to `executor`, and counts it in `active()` until it finishes. Finished frames are destroyed
by the next `spawn` or by the destructor.

`requestStop()` requests stop for the scope. `stopToken()` returns its token. A task spawned into the scope, and
each task it awaits, inherits the token. Stop is observed only when a Task finishes, not at every `co_await`:

- A skippable task is waiting on a child. When that child finishes after stop was requested, the waiting task is not
  resumed. Skippable tasks are `Task<void>` and `Task<Result<V>>`.
- A skipped `Task<Result<V>>` ends with `async.cancelled` (`nacar::async_errors::CANCELLED`). `attempt` returns that
  error.
- A skipped `Task<void>` ends without running its code after the `co_await`, and reports nothing.

`close()` returns a `Task<void>`. It requests stop, then completes when `active()` reaches zero:
`co_await scope.close();`. If the scope is already empty, it completes at once.

Destroying a `TaskScope` while tasks are active calls `std::abort()`. Call `close()` and wait for it first.

## ThreadPool and ManualExecutor

Both implement `Executor`, which has one operation: `post(std::coroutine_handle<>)`.

`ThreadPool(threads)` starts `threads` worker threads that run the posted handles. `ThreadPool(0)` starts one worker.
Destroying the pool stops the workers only after the queued handles have run, so queued work is drained.

`ManualExecutor` runs handles on the calling thread:

- `runOne()` runs one ready handle and returns `true`. It returns `false` when none is ready, and does not wait.
- `runAll()` runs ready handles until none is left, and returns how many ran.
- `waitAndRunOne(timeout)` waits up to `timeout` for a handle, runs it, and returns `true`. It returns `false` on
  timeout.

`post` may be called from any thread.

## Limits

- `ThreadPool(0)` clamps to one worker.
- `TaskScope::close()` supports one waiter. A second `close()` while one is pending is not supported.
- `ManualExecutor` does not drain on destruction. Handles still queued are dropped and never run, and their frames are not destroyed. Their tasks stay
  active, so destroying their `TaskScope` aborts.
- `co_await` on a moved-from `Task` is undefined behaviour.
- A plain awaitable, meaning anything that is not a nacar Task or Result, is not a cancellation point.
- `Task<int>`, and any Task other than `Task<void>` or `Task<Result<V>>`, is not cancellable: stop never skips it.
- `nacar::test::run` has no timeout. A task that never finishes hangs the test.

## Errors

| Code | When |
|---|---|
| `async.cancelled` | a `Task<Result<V>>` was skipped because stop was requested; `attempt` returns it as the error |

The message is "The operation was cancelled before it completed".

## Compilers: GCC at -O0

GCC at `-O0` needs `-foptimize-sibling-calls` in every consumer that compiles these headers. Without it, a long chain
of synchronous awaits overflows the stack: in a scratch experiment, one task that awaited about 60,000 immediately
completed tasks crashed. Clang at `-O0` and GCC at `-O2` did not need the flag in the same experiment. In this
repository the flag is applied to nacar targets by `nacar_apply_tail_calls` in `cmake/nacar-tail-calls.cmake`. The
flag is GNU-only.

The flag does not help under GCC's AddressSanitizer at `-O0`: ASan's stack instrumentation keeps every frame, so the
transfer between tasks is never a tail call. With an 8 MiB stack, a chain of 5,000 synchronous awaits passed and one of
20,000 overflowed, on both the success and the error path. Use clang for ASan builds, as the `asan` preset does.
