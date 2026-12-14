#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <nacar/base/async/attempt.hxx>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/offload.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/test/run.hxx>
#include <utility>

namespace
{
constexpr nacar::ErrorDefinition FAILURE{.code = "test.failure",
                                         .message = "Test failure"};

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

nacar::Result<int> checkedValue(int value)
{
  if (value < 0) {
    return nacar::fail(FAILURE, "negative");
  }
  return value;
}

nacar::Result<void> checkedVoid(bool ok)
{
  if (!ok) {
    return nacar::fail(FAILURE, "not ok");
  }
  return {};
}

nacar::Task<nacar::Result<int>> sumChecked(int first, int second,
                                           std::reference_wrapper<int> skipped)
{
  const auto left = co_await checkedValue(first);
  const auto right = co_await checkedValue(second);
  ++skipped.get();
  co_return left + right;
}

nacar::Task<nacar::Result<int>>
leafResult(int value, std::reference_wrapper<Counter> counter)
{
  const auto probe = Probe{counter.get()};
  if (value < 0) {
    co_return nacar::fail(FAILURE, "leaf");
  }
  co_return value;
}

nacar::Task<nacar::Result<int>>
middleResult(int value, std::reference_wrapper<Counter> counter,
             std::reference_wrapper<int> reached)
{
  const auto probe = Probe{counter.get()};
  const auto leaf = co_await leafResult(value, counter);
  ++reached.get();
  co_return leaf + 1;
}

nacar::Task<nacar::Result<int>>
outerResult(int value, std::reference_wrapper<Counter> counter,
            std::reference_wrapper<int> reached)
{
  const auto probe = Probe{counter.get()};
  const auto middle = co_await middleResult(value, counter, reached);
  ++reached.get();
  co_return middle * 10;
}

nacar::Task<nacar::Result<void>> voidOk()
{
  co_return {};
}

nacar::Task<nacar::Result<void>> voidFail()
{
  co_return nacar::fail(FAILURE, "void");
}

nacar::Task<nacar::Result<int>>
propagatesVoid(std::reference_wrapper<int> reached)
{
  co_await voidFail();
  ++reached.get();
  co_return 1;
}

nacar::Task<nacar::Result<int>>
propagatesVoidSuccess(std::reference_wrapper<int> reached)
{
  co_await voidOk();
  ++reached.get();
  co_return 2;
}

nacar::Task<nacar::Result<int>>
propagatesResultVoid(std::reference_wrapper<int> reached)
{
  co_await checkedVoid(false);
  ++reached.get();
  co_return 3;
}

nacar::Task<int> observeAttempt(int value,
                                std::reference_wrapper<Counter> counter,
                                std::reference_wrapper<int> reached)
{
  const auto result = co_await nacar::attempt(leafResult(value, counter));
  ++reached.get();
  co_return result ? *result : -1;
}

nacar::Task<nacar::Result<int>>
attemptThenReturn(int value, std::reference_wrapper<Counter> counter,
                  std::reference_wrapper<int> reached)
{
  const auto result = co_await nacar::attempt(leafResult(value, counter));
  ++reached.get();
  co_return result;
}

nacar::Task<void> recordAttempt(int value,
                                std::reference_wrapper<Counter> counter,
                                std::reference_wrapper<int> reached,
                                std::reference_wrapper<nacar::Result<int>> slot)
{
  slot.get() = co_await nacar::attempt(outerResult(value, counter, reached));
}
}

TEST_CASE("co_await of a successful Result yields its value")
{
  auto skipped = 0;
  const auto result = nacar::test::run(sumChecked(2, 3, std::ref(skipped)));

  REQUIRE(result.has_value());
  CHECK(*result == 5);
  CHECK(skipped == 1);
}

TEST_CASE("co_await of a failed Result completes the coroutine with its error")
{
  auto skipped = 0;
  const auto result = nacar::test::run(sumChecked(-1, 3, std::ref(skipped)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(result.error().detail == "negative");
  CHECK(skipped == 0);
}

TEST_CASE("a failure in the second co_await skips the code after it")
{
  auto skipped = 0;
  const auto result = nacar::test::run(sumChecked(3, -4, std::ref(skipped)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(skipped == 0);
}

TEST_CASE("an error three levels deep stops at the first failing co_await")
{
  auto counter = Counter{};
  auto reached = 0;
  const auto result =
      nacar::test::run(outerResult(-1, std::ref(counter), std::ref(reached)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(result.error().detail == "leaf");
  CHECK(reached == 0);
}

TEST_CASE("an error three levels deep destroys every local exactly once")
{
  auto counter = Counter{};
  auto reached = 0;
  static_cast<void>(
      nacar::test::run(outerResult(-1, std::ref(counter), std::ref(reached))));

  CHECK(counter.constructed == 3);
  CHECK(counter.destroyed == 3);
}

TEST_CASE("a success three levels deep returns the composed value")
{
  auto counter = Counter{};
  auto reached = 0;
  const auto result =
      nacar::test::run(outerResult(4, std::ref(counter), std::ref(reached)));

  REQUIRE(result.has_value());
  CHECK(*result == 50);
  CHECK(reached == 2);
  CHECK(counter.constructed == 3);
  CHECK(counter.destroyed == 3);
}

TEST_CASE("co_await of a failed Task<Result<void>> propagates its error")
{
  auto reached = 0;
  const auto result = nacar::test::run(propagatesVoid(std::ref(reached)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(reached == 0);
}

TEST_CASE("co_await of a successful Task<Result<void>> continues")
{
  auto reached = 0;
  const auto result =
      nacar::test::run(propagatesVoidSuccess(std::ref(reached)));

  REQUIRE(result.has_value());
  CHECK(*result == 2);
  CHECK(reached == 1);
}

TEST_CASE("co_await of a failed Result<void> propagates its error")
{
  auto reached = 0;
  const auto result = nacar::test::run(propagatesResultVoid(std::ref(reached)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(reached == 0);
}

TEST_CASE("co_return {} from Task<Result<void>> is a success")
{
  CHECK(nacar::test::run(voidOk()).has_value());
}

TEST_CASE("co_return of an error from Task<Result<void>> is a failure")
{
  const auto result = nacar::test::run(voidFail());

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
}

TEST_CASE("attempt yields the error of a failed Task<Result> instead of "
          "propagating it")
{
  auto counter = Counter{};
  auto reached = 0;
  const auto value = nacar::test::run(
      observeAttempt(-1, std::ref(counter), std::ref(reached)));

  CHECK(value == -1);
  CHECK(reached == 1);
  CHECK(counter.constructed == 1);
  CHECK(counter.destroyed == 1);
}

TEST_CASE("attempt yields the value of a successful Task<Result>")
{
  auto counter = Counter{};
  auto reached = 0;
  const auto value =
      nacar::test::run(observeAttempt(9, std::ref(counter), std::ref(reached)));

  CHECK(value == 9);
  CHECK(reached == 1);
}

TEST_CASE("a Task<Result> can return the Result it obtained from attempt")
{
  auto counter = Counter{};
  auto reached = 0;
  const auto result = nacar::test::run(
      attemptThenReturn(-2, std::ref(counter), std::ref(reached)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(reached == 1);
}

TEST_CASE("a Task<void> that awaits attempt receives the propagated error")
{
  auto counter = Counter{};
  auto reached = 0;
  auto slot = nacar::Result<int>{0};
  nacar::test::run(
      recordAttempt(-3, std::ref(counter), std::ref(reached), std::ref(slot)));

  REQUIRE_FALSE(slot.has_value());
  CHECK(nacar::is(slot.error(), FAILURE));
  CHECK(reached == 0);
  CHECK(counter.constructed == counter.destroyed);
}

namespace
{
nacar::Task<void> hop(std::reference_wrapper<nacar::Executor> executor)
{
  co_await nacar::offload(executor.get(), [] {});
}

nacar::Task<nacar::Result<int>>
failAfterHop(std::reference_wrapper<nacar::Executor> executor,
             std::reference_wrapper<Counter> counter)
{
  const auto probe = Probe{counter.get()};
  co_await hop(executor);
  co_return nacar::fail(FAILURE, "late");
}

nacar::Task<nacar::Result<int>>
consumeLate(std::reference_wrapper<nacar::Executor> executor,
            std::reference_wrapper<Counter> counter,
            std::reference_wrapper<int> reached)
{
  const auto probe = Probe{counter.get()};
  const auto value = co_await failAfterHop(executor, counter);
  ++reached.get();
  co_return value;
}

nacar::Task<void> recordLate(std::reference_wrapper<nacar::Executor> executor,
                             std::reference_wrapper<Counter> counter,
                             std::reference_wrapper<nacar::Result<int>> slot,
                             std::reference_wrapper<int> reached)
{
  slot.get() = co_await nacar::attempt(consumeLate(executor, counter, reached));
}
}

TEST_CASE("an error that arrives after an asynchronous hop propagates and "
          "destroys every frame once")
{
  auto counter = Counter{};
  auto reached = 0;
  auto slot = nacar::Result<int>{0};
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  scope.spawn(executor, recordLate(std::ref(executor), std::ref(counter),
                                   std::ref(slot), std::ref(reached)));
  while (scope.active() != 0) {
    executor.waitAndRunOne(std::chrono::milliseconds{1000});
  }

  REQUIRE_FALSE(slot.has_value());
  CHECK(nacar::is(slot.error(), FAILURE));
  CHECK(slot.error().detail == "late");
  CHECK(reached == 0);
}

namespace
{
nacar::Task<nacar::Result<int>>
failingLeaf(std::reference_wrapper<Counter> counter)
{
  const auto probe = Probe{counter.get()};
  co_await checkedValue(-1);
  co_return 0;
}

nacar::Task<nacar::Result<int>>
passThrough(nacar::Task<nacar::Result<int>> inner,
            std::reference_wrapper<Counter> counter,
            std::reference_wrapper<int> after)
{
  const auto probe = Probe{counter.get()};
  const auto value = co_await std::move(inner);
  ++after.get();
  co_return value + 1;
}

nacar::Task<nacar::Result<int>>
parkedLeaf(std::reference_wrapper<nacar::Executor> executor,
           std::reference_wrapper<Counter> counter)
{
  const auto probe = Probe{counter.get()};
  co_await hop(executor);
  co_return 1;
}

nacar::Task<void> receiveChain(nacar::Task<nacar::Result<int>> chain,
                               std::reference_wrapper<nacar::Result<int>> slot)
{
  slot.get() = co_await nacar::attempt(std::move(chain));
}
}

TEST_CASE("an error propagated through 100000 nested awaits destroys every "
          "frame once")
{
  auto counter = Counter{};
  auto after = 0;
  auto chain = failingLeaf(std::ref(counter));
  for (auto depth = 0; depth < 100000; ++depth) {
    auto next =
        passThrough(std::move(chain), std::ref(counter), std::ref(after));
    chain = std::move(next);
  }
  const auto result = nacar::test::run(std::move(chain));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(result.error().detail == "negative");
  CHECK(after == 0);
  CHECK(counter.constructed == 100001);
  CHECK(counter.destroyed == 100001);
}

TEST_CASE("a success through 100000 nested awaits returns the composed value "
          "and destroys every frame once")
{
  auto counter = Counter{};
  auto after = 0;
  auto chain = leafResult(0, std::ref(counter));
  for (auto depth = 0; depth < 100000; ++depth) {
    auto next =
        passThrough(std::move(chain), std::ref(counter), std::ref(after));
    chain = std::move(next);
  }
  const auto result = nacar::test::run(std::move(chain));

  REQUIRE(result.has_value());
  CHECK(*result == 100000);
  CHECK(after == 100000);
  CHECK(counter.constructed == 100001);
  CHECK(counter.destroyed == 100001);
}

TEST_CASE("a cancelled chain of 100000 nested awaits destroys every skipped "
          "frame once")
{
  auto executor = nacar::ManualExecutor{};
  auto counter = Counter{};
  auto after = 0;
  auto slot = nacar::Result<int>{0};
  auto chain = parkedLeaf(std::ref(executor), std::ref(counter));
  for (auto depth = 0; depth < 100000; ++depth) {
    auto next =
        passThrough(std::move(chain), std::ref(counter), std::ref(after));
    chain = std::move(next);
  }
  auto scope = nacar::TaskScope{};
  scope.spawn(executor, receiveChain(std::move(chain), std::ref(slot)));
  CHECK(executor.runOne());
  scope.requestStop();
  while (scope.active() != 0) {
    executor.waitAndRunOne(std::chrono::milliseconds{1000});
  }

  CHECK(slot.has_value());
  CHECK(after == 0);
  CHECK(counter.constructed == 100001);
  CHECK(counter.destroyed == 100001);
}
