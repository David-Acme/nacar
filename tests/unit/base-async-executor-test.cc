#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <functional>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <thread>

namespace
{
struct Record
{
  nacar::Executor* seen = nullptr;
  std::thread::id thread;
};

nacar::Task<void> recordExecutor(std::reference_wrapper<Record> record)
{
  record.get().seen = nacar::currentExecutor();
  record.get().thread = std::this_thread::get_id();
  co_return;
}

nacar::Task<void> markRan(std::reference_wrapper<int> ran)
{
  ++ran.get();
  co_return;
}

struct RunNestedSpec
{
  std::reference_wrapper<nacar::ManualExecutor> inner;
  std::reference_wrapper<nacar::TaskScope> innerScope;
  std::reference_wrapper<Record> record;
};

nacar::Task<void> runNested(RunNestedSpec spec)
{
  spec.innerScope.get().spawn(spec.inner.get(), recordExecutor(spec.record));
  spec.inner.get().runAll();
  spec.record.get().seen = nacar::currentExecutor();
  co_return;
}
}

TEST_CASE("currentExecutor is null on a thread that runs no executor")
{
  CHECK(nacar::currentExecutor() == nullptr);
}

TEST_CASE("runOne on an empty ManualExecutor returns false")
{
  auto executor = nacar::ManualExecutor{};
  CHECK_FALSE(executor.runOne());
}

TEST_CASE("runAll on an empty ManualExecutor runs nothing")
{
  auto executor = nacar::ManualExecutor{};
  CHECK(executor.runAll() == 0);
}

TEST_CASE("runAll runs every posted handle and returns how many it ran")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto ran = 0;
  scope.spawn(executor, markRan(std::ref(ran)));
  scope.spawn(executor, markRan(std::ref(ran)));
  scope.spawn(executor, markRan(std::ref(ran)));

  CHECK(executor.runAll() == 3);
  CHECK(ran == 3);
  CHECK(scope.active() == 0);
}

TEST_CASE("a handle runs with its ManualExecutor as current and the thread is "
          "restored")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto record = Record{};
  scope.spawn(executor, recordExecutor(std::ref(record)));

  CHECK(executor.runOne());
  CHECK(record.seen == &executor);
  CHECK(record.thread == std::this_thread::get_id());
  CHECK(nacar::currentExecutor() == nullptr);
}

TEST_CASE("a nested ManualExecutor restores the outer executor as current")
{
  auto outer = nacar::ManualExecutor{};
  auto outerScope = nacar::TaskScope{};
  auto inner = nacar::ManualExecutor{};
  auto innerScope = nacar::TaskScope{};
  auto record = Record{};
  outerScope.spawn(outer,
                   runNested(RunNestedSpec{.inner = std::ref(inner),
                                           .innerScope = std::ref(innerScope),
                                           .record = std::ref(record)}));

  CHECK(outer.runOne());
  CHECK(record.seen == &outer);
  CHECK(nacar::currentExecutor() == nullptr);
  CHECK(innerScope.active() == 0);
}

TEST_CASE("waitAndRunOne with a zero timeout and no work returns false")
{
  auto executor = nacar::ManualExecutor{};
  CHECK_FALSE(executor.waitAndRunOne(std::chrono::milliseconds{0}));
}

TEST_CASE("waitAndRunOne runs work that another thread posts")
{
  auto executor = nacar::ManualExecutor{};
  auto scope = nacar::TaskScope{};
  auto ran = 0;
  auto poster = std::thread{[&executor, &scope, &ran] {
    scope.spawn(executor, markRan(std::ref(ran)));
  }};

  CHECK(executor.waitAndRunOne(std::chrono::seconds{10}));
  poster.join();
  CHECK(ran == 1);
  CHECK(scope.active() == 0);
}
