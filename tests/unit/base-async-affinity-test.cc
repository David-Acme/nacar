#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/offload.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <nacar/base/async/thread-pool.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/test/run.hxx>
#include <thread>

namespace
{
constexpr nacar::ErrorDefinition FAILURE{.code = "test.failure",
                                         .message = "Test failure"};

struct Record
{
  nacar::Executor* before = nullptr;
  nacar::Executor* after = nullptr;
  nacar::Executor* childSeen = nullptr;
  std::thread::id worker;
  std::thread::id resumed;
};

void drive(nacar::ManualExecutor& executor, const nacar::TaskScope& scope)
{
  while (scope.active() != 0) {
    executor.waitAndRunOne(std::chrono::milliseconds{1000});
  }
}

nacar::Task<int> innerExecutor(std::reference_wrapper<Record> record)
{
  record.get().childSeen = nacar::currentExecutor();
  co_return 1;
}

nacar::Task<void> crossPool(std::reference_wrapper<nacar::ThreadPool> pool,
                            std::reference_wrapper<Record> record)
{
  record.get().before = nacar::currentExecutor();
  co_await nacar::offload(pool.get(), [record] {
    record.get().worker = std::this_thread::get_id();
  });
  record.get().after = nacar::currentExecutor();
  record.get().resumed = std::this_thread::get_id();
}

nacar::Task<void> synchronousChild(std::reference_wrapper<Record> record)
{
  record.get().before = nacar::currentExecutor();
  co_await innerExecutor(record);
  record.get().after = nacar::currentExecutor();
}

nacar::Task<int> doubledOnPool(std::reference_wrapper<nacar::ThreadPool> pool,
                               int value)
{
  const auto doubled =
      co_await nacar::offload(pool.get(), [value] { return value * 2; });
  co_return doubled;
}

nacar::Task<nacar::Result<int>>
failingOnPool(std::reference_wrapper<nacar::ThreadPool> pool)
{
  co_return co_await nacar::offload(pool.get(), [] {
    return nacar::Result<int>{nacar::fail(FAILURE, "pool")};
  });
}

nacar::Task<nacar::Result<int>>
succeedingOnPool(std::reference_wrapper<nacar::ThreadPool> pool)
{
  co_return co_await nacar::offload(pool.get(),
                                    [] { return nacar::Result<int>{5}; });
}
}

TEST_CASE("a task spawned on a ManualExecutor sees that executor as current")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto record = Record{};
  scope.spawn(executor, synchronousChild(std::ref(record)));
  drive(executor, scope);

  CHECK(record.before == &executor);
  CHECK(record.childSeen == &executor);
  CHECK(record.after == &executor);
}

TEST_CASE("an offload resumes the awaiter on its own executor and thread")
{
  auto pool = nacar::ThreadPool{2};
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto record = Record{};
  scope.spawn(executor, crossPool(std::ref(pool), std::ref(record)));
  drive(executor, scope);

  CHECK(record.before == &executor);
  CHECK(record.after == &executor);
  CHECK(record.resumed == std::this_thread::get_id());
  CHECK(record.worker != std::this_thread::get_id());
}

TEST_CASE("run returns the value computed by offload on a pool thread")
{
  auto pool = nacar::ThreadPool{2};
  CHECK(nacar::test::run(doubledOnPool(std::ref(pool), 21)) == 42);
}

TEST_CASE("offload carries a successful Result through a Task<Result>")
{
  auto pool = nacar::ThreadPool{2};
  const auto result = nacar::test::run(succeedingOnPool(std::ref(pool)));

  REQUIRE(result.has_value());
  CHECK(*result == 5);
}

TEST_CASE("offload carries a failed Result through a Task<Result>")
{
  auto pool = nacar::ThreadPool{2};
  const auto result = nacar::test::run(failingOnPool(std::ref(pool)));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), FAILURE));
  CHECK(result.error().detail == "pool");
}

TEST_CASE("offload of a void function completes its awaiter")
{
  auto pool = nacar::ThreadPool{1};
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto record = Record{};
  scope.spawn(executor, crossPool(std::ref(pool), std::ref(record)));
  drive(executor, scope);

  CHECK(record.after == &executor);
}
