#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/offload.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <nacar/base/async/thread-pool.hxx>

namespace
{
nacar::Task<void> bump(std::reference_wrapper<std::atomic<int>> counter)
{
  counter.get().fetch_add(1);
  co_return;
}

nacar::Task<void> offloadBump(std::reference_wrapper<nacar::ThreadPool> pool,
                              std::reference_wrapper<std::atomic<int>> counter)
{
  co_await nacar::offload(pool.get(),
                          [counter] { counter.get().fetch_add(1); });
}

void drive(nacar::ManualExecutor& executor, const nacar::TaskScope& scope)
{
  while (scope.active() != 0) {
    executor.waitAndRunOne(std::chrono::milliseconds{1000});
  }
}
}

TEST_CASE("ThreadPool runs 10000 posted tasks across its threads and drains "
          "them on destruction")
{
  auto counter = std::atomic<int>{0};
  auto scope = nacar::TaskScope{};
  {
    auto pool = nacar::ThreadPool{4};
    for (auto index = 0; index < 10000; ++index) {
      scope.spawn(pool, bump(std::ref(counter)));
    }
  }

  CHECK(counter.load() == 10000);
  CHECK(scope.active() == 0);
}

TEST_CASE("ThreadPool destruction runs work that is still queued")
{
  auto counter = std::atomic<int>{0};
  auto scope = nacar::TaskScope{};
  {
    auto pool = nacar::ThreadPool{1};
    for (auto index = 0; index < 1000; ++index) {
      scope.spawn(pool, bump(std::ref(counter)));
    }
  }

  CHECK(counter.load() == 1000);
  CHECK(scope.active() == 0);
}

TEST_CASE("a ThreadPool created with zero threads still runs its work")
{
  auto counter = std::atomic<int>{0};
  auto scope = nacar::TaskScope{};
  {
    auto pool = nacar::ThreadPool{0};
    scope.spawn(pool, bump(std::ref(counter)));
  }

  CHECK(counter.load() == 1);
}

TEST_CASE("1000 concurrent offloads to a 4-thread pool all complete")
{
  auto counter = std::atomic<int>{0};
  auto pool = nacar::ThreadPool{4};
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  for (auto index = 0; index < 1000; ++index) {
    scope.spawn(executor, offloadBump(std::ref(pool), std::ref(counter)));
  }
  drive(executor, scope);

  CHECK(counter.load() == 1000);
  CHECK(scope.active() == 0);
}
