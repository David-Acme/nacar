#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <coroutine>
#include <cstddef>
#include <functional>
#include <nacar/base/async/async-errors.hxx>
#include <nacar/base/async/attempt.hxx>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <utility>

namespace
{
struct Counter
{
  int constructed = 0;
  int destroyed = 0;
};

class Probe final
{
public:
  explicit Probe(Counter& counter) : counter_{&counter}
  {
    ++counter_->constructed;
  }

  Probe(Probe&& other) noexcept
      : counter_{std::exchange(other.counter_, nullptr)}
  {
  }

  Probe(const Probe&) = delete;
  Probe& operator=(const Probe&) = delete;
  Probe& operator=(Probe&&) = delete;

  ~Probe()
  {
    if (counter_ != nullptr) {
      ++counter_->destroyed;
    }
  }

private:
  Counter* counter_;
};

class Hop final
{
public:
  explicit Hop(nacar::Executor& executor) : executor_{&executor} {}

  bool await_ready() const noexcept { return false; }

  void await_suspend(std::coroutine_handle<> handle) const
  {
    executor_->post(handle);
  }

  void await_resume() const noexcept {}

private:
  nacar::Executor* executor_;
};

nacar::Task<void> pause(std::reference_wrapper<nacar::Executor> executor)
{
  co_await Hop{executor.get()};
}

nacar::Task<void>
markAfterPause(std::reference_wrapper<nacar::Executor> executor,
               std::reference_wrapper<int> ran)
{
  co_await pause(executor);
  ++ran.get();
}

nacar::Task<nacar::Result<int>>
resultAfterPause(std::reference_wrapper<nacar::Executor> executor,
                 std::reference_wrapper<int> ran)
{
  co_await pause(executor);
  ++ran.get();
  co_return 42;
}

struct ObserveResultSpec
{
  std::reference_wrapper<nacar::Executor> executor;
  std::reference_wrapper<nacar::Result<int>> slot;
  std::reference_wrapper<int> ran;
};

nacar::Task<int> observeResult(ObserveResultSpec spec)
{
  spec.slot.get() =
      co_await nacar::attempt(resultAfterPause(spec.executor, spec.ran));
  co_return 0;
}

struct ObserveRootSpec
{
  std::reference_wrapper<nacar::Executor> executor;
  std::reference_wrapper<nacar::Result<int>> slot;
  std::reference_wrapper<int> ran;
};

nacar::Task<void> observeRoot(ObserveRootSpec spec)
{
  co_await observeResult(ObserveResultSpec{.executor = spec.executor,
                                           .slot = spec.slot,
                                           .ran = spec.ran});
}

struct WaitForCloseSpec
{
  std::reference_wrapper<nacar::TaskScope> scope;
  std::reference_wrapper<int> closed;
  std::reference_wrapper<std::size_t> activeAtClose;
};

nacar::Task<void> waitForClose(WaitForCloseSpec spec)
{
  co_await spec.scope.get().close();
  spec.activeAtClose.get() = spec.scope.get().active();
  ++spec.closed.get();
}

nacar::Task<void>
closeImmediately(std::reference_wrapper<nacar::TaskScope> scope,
                 std::reference_wrapper<int> closed)
{
  co_await scope.get().close();
  ++closed.get();
}

nacar::Task<void> holdsProbe([[maybe_unused]] Probe probe)
{
  co_return;
}

nacar::Task<void>
probeAfterPause(std::reference_wrapper<nacar::Executor> executor,
                [[maybe_unused]] Probe probe)
{
  co_await pause(executor);
}

void drive(nacar::ManualExecutor& executor, const nacar::TaskScope& scope)
{
  while (scope.active() != 0) {
    executor.waitAndRunOne(std::chrono::milliseconds{1000});
  }
}
}

TEST_CASE("active counts a spawned task until it finishes")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto ran = 0;
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  CHECK(scope.active() == 3);

  CHECK(executor.runOne());
  CHECK(executor.runOne());
  CHECK(executor.runOne());
  CHECK(scope.active() == 3);
  CHECK(executor.runOne());
  CHECK(scope.active() == 2);
  CHECK(ran == 1);
  drive(executor, scope);
  CHECK(scope.active() == 0);
  CHECK(ran == 3);
}

TEST_CASE("close completes only after every spawned task finished")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto closed = 0;
  auto activeAtClose = std::size_t{99};
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(closed)));
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(closed)));
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(closed)));
  auto waiterScope = nacar::TaskScope{};
  waiterScope.spawn(executor,
                    waitForClose(WaitForCloseSpec{.scope = std::ref(scope),
                                                  .closed = std::ref(closed),
                                                  .activeAtClose = std::ref(
                                                      activeAtClose)}));
  CHECK(executor.runOne());
  CHECK(executor.runOne());
  CHECK(executor.runOne());
  CHECK(executor.runOne());
  CHECK(scope.active() == 3);
  CHECK(executor.runOne());
  CHECK(scope.active() == 2);
  CHECK(executor.runOne());
  CHECK(scope.active() == 1);
  drive(executor, scope);

  CHECK(scope.active() == 0);
  CHECK(activeAtClose == 0);
}

TEST_CASE("close on an empty scope completes without suspending")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto closer = nacar::TaskScope{};
  auto closed = 0;
  closer.spawn(executor, closeImmediately(std::ref(scope), std::ref(closed)));
  drive(executor, closer);

  CHECK(closed == 1);
  CHECK(scope.active() == 0);
}

TEST_CASE("requestStop sets the stop token of the scope")
{
  auto scope = nacar::TaskScope{};
  CHECK_FALSE(scope.stopToken().stop_requested());
  scope.requestStop();
  CHECK(scope.stopToken().stop_requested());
}

TEST_CASE(
    "requestStop makes a waiting Task<void> child end without running its rest")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto ran = 0;
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  CHECK(executor.runOne());
  scope.requestStop();
  drive(executor, scope);

  CHECK(ran == 0);
  CHECK(scope.active() == 0);
}

TEST_CASE(
    "requestStop makes a waiting Task<Result> child finish with CANCELLED")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto slot = nacar::Result<int>{0};
  auto ran = 0;
  scope.spawn(executor,
              observeRoot(ObserveRootSpec{.executor = std::ref(executor),
                                          .slot = std::ref(slot),
                                          .ran = std::ref(ran)}));
  CHECK(executor.runOne());
  scope.requestStop();
  drive(executor, scope);

  REQUIRE_FALSE(slot.has_value());
  CHECK(nacar::is(slot.error(), nacar::async_errors::CANCELLED));
  CHECK(ran == 0);
}

TEST_CASE(
    "a spawned task that is cancelled while waiting destroys its frames once")
{
  auto executor = nacar::ManualExecutor{};
  auto counter = Counter{};
  {
    auto scope = nacar::TaskScope{};
    scope.spawn(executor, probeAfterPause(std::ref(executor), Probe{counter}));
    CHECK(executor.runOne());
    scope.requestStop();
    drive(executor, scope);
  }

  CHECK(counter.constructed == 1);
  CHECK(counter.destroyed == 1);
}

TEST_CASE("the stop token is shared by every task spawned in the scope")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto ran = 0;
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  CHECK(executor.runOne());
  CHECK(executor.runOne());
  scope.requestStop();
  drive(executor, scope);

  CHECK(ran == 0);
}

TEST_CASE("destroying a scope destroys its tasks' frames exactly once")
{
  auto executor = nacar::ManualExecutor{};
  auto counter = Counter{};
  {
    auto scope = nacar::TaskScope{};
    scope.spawn(executor, holdsProbe(Probe{counter}));
    drive(executor, scope);
    CHECK(counter.constructed == 1);
  }

  CHECK(counter.destroyed == 1);
}

TEST_CASE("the next spawn reclaims the frame of a finished task")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto counter = Counter{};
  scope.spawn(executor, holdsProbe(Probe{counter}));
  drive(executor, scope);
  CHECK(counter.destroyed == 0);

  auto ran = 0;
  scope.spawn(executor, markAfterPause(std::ref(executor), std::ref(ran)));
  CHECK(counter.destroyed == 1);
  drive(executor, scope);
  CHECK(ran == 1);
}
