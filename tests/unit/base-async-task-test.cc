#include <catch2/catch_test_macros.hpp>
#include <csignal>
#include <cstdint>
#include <memory>
#include <nacar/base/async/task.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/test/run.hxx>
#include <string>
#include <sys/wait.h>
#include <type_traits>
#include <unistd.h>
#include <utility>
#include <vector>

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

nacar::Task<int> value(int number)
{
  co_return number;
}

nacar::Task<std::string> text()
{
  co_return std::string{"nacar"};
}

nacar::Task<void> nothing()
{
  co_return;
}

nacar::Task<std::unique_ptr<int>> boxed()
{
  co_return std::make_unique<int>(7);
}

nacar::Task<nacar::Result<int>> resultValue()
{
  co_return 1;
}

nacar::Task<nacar::Result<void>> resultVoid()
{
  co_return nacar::Result<void>{};
}

nacar::Task<int> sumOfValues()
{
  const auto first = co_await value(1);
  const auto second = co_await value(2);
  co_return first + second;
}

nacar::Task<int> sequentialChain(std::int64_t count)
{
  auto total = 0;
  for (auto index = std::int64_t{0}; index < count; ++index) {
    total += co_await value(1);
  }
  co_return total;
}

nacar::Task<int> addOneTo(nacar::Task<int> inner)
{
  co_return 1 + co_await std::move(inner);
}

void deepen(nacar::Task<int>& chain)
{
  auto next = addOneTo(std::move(chain));
  chain = std::move(next);
}

template <typename T>
void moveAssign(nacar::Task<T>& target, nacar::Task<T>& source)
{
  target = std::move(source);
}

nacar::Task<void> holdsProbe([[maybe_unused]] Probe probe)
{
  co_return;
}

nacar::Task<void> awaitMovedChild(Probe probe)
{
  auto child = holdsProbe(std::move(probe));
  co_await std::move(child);
}
}

TEST_CASE("run returns the value of a Task<int>")
{
  CHECK(nacar::test::run(value(41)) == 41);
}

TEST_CASE("run returns the string of a Task<std::string>")
{
  CHECK(nacar::test::run(text()) == "nacar");
}

TEST_CASE("run completes a Task<void>")
{
  static_assert(std::is_void_v<decltype(nacar::test::run(nothing()))>);
  nacar::test::run(nothing());
}

TEST_CASE("run returns a move-only result by move")
{
  auto pointer = nacar::test::run(boxed());

  REQUIRE(pointer != nullptr);
  CHECK(*pointer == 7);
}

TEST_CASE("co_await composes synchronous values")
{
  CHECK(nacar::test::run(sumOfValues()) == 3);
}

TEST_CASE("a chain of 100000 synchronous awaits does not overflow the stack")
{
  CHECK(nacar::test::run(sequentialChain(100000)) == 100000);
}

TEST_CASE("a chain of 1000000 synchronous awaits does not overflow the stack")
{
  CHECK(nacar::test::run(sequentialChain(1000000)) == 1000000);
}

TEST_CASE(
    "a nested chain of 100000 synchronous awaits does not overflow the stack")
{
  auto chain = value(0);
  for (auto depth = std::int64_t{0}; depth < 100000; ++depth) {
    deepen(chain);
  }
  const auto total = nacar::test::run(std::move(chain));
  CHECK(total == 100000);
}

TEST_CASE("a never-started Task destroys its frame and parameters exactly once")
{
  auto counter = Counter{};
  {
    const auto task = holdsProbe(Probe{counter});
    CHECK(counter.constructed == 1);
    CHECK(counter.destroyed == 0);
  }
  CHECK(counter.destroyed == 1);
}

TEST_CASE("run destroys a finished Task exactly once")
{
  auto counter = Counter{};
  nacar::test::run(holdsProbe(Probe{counter}));

  CHECK(counter.constructed == 1);
  CHECK(counter.destroyed == 1);
}

TEST_CASE("an awaited child moved out of its variable is destroyed once")
{
  auto counter = Counter{};
  nacar::test::run(awaitMovedChild(Probe{counter}));

  CHECK(counter.constructed == 1);
  CHECK(counter.destroyed == 1);
}

TEST_CASE("move assignment destroys the frame it replaces exactly once")
{
  auto counter = Counter{};
  {
    auto first = holdsProbe(Probe{counter});
    auto second = holdsProbe(Probe{counter});
    first = std::move(second);
    CHECK(counter.destroyed == 1);
  }
  CHECK(counter.constructed == 2);
  CHECK(counter.destroyed == 2);
}

TEST_CASE("a moved-from Task owns no frame and destroys nothing")
{
  auto counter = Counter{};
  {
    auto first = holdsProbe(Probe{counter});
    const auto second = std::move(first);
    CHECK(counter.destroyed == 0);
  }
  CHECK(counter.destroyed == 1);
}

TEST_CASE("move-assigning a Task to itself keeps its frame")
{
  auto task = value(3);
  moveAssign(task, task);
  const auto result = nacar::test::run(std::move(task));
  CHECK(result == 3);
}

TEST_CASE("move-assigning a void Task to itself keeps its frame")
{
  auto counter = Counter{};
  auto task = holdsProbe(Probe{counter});
  moveAssign(task, task);
  nacar::test::run(std::move(task));
  CHECK(counter.destroyed == 1);
}

TEST_CASE("never-started Tasks of value types are destroyed without running")
{
  {
    const auto number = value(1);
    const auto message = text();
    const auto box = boxed();
  }
  CHECK(nacar::test::run(value(2)) == 2);
}

TEST_CASE("never-started Tasks of Result types are destroyed without running")
{
  {
    const auto pendingValue = resultValue();
    const auto pendingVoid = resultVoid();
  }
  const auto result = nacar::test::run(resultValue());
  CHECK(result.has_value());
}

TEST_CASE("resumeOn returns the handle of a Task that has no executor yet")
{
  auto task = nothing();
  const auto handle = nacar::async_detail::TaskAccess<void>::release(task);
  CHECK(nacar::async_detail::resumeOn(handle.promise()).address() ==
        handle.address());
  handle.destroy();
}

namespace
{
constexpr unsigned SIGNAL_BITS = 0x7FU;

template <typename Body>
int signalOfChild(Body body)
{
  const auto pid = fork();
  if (pid == 0) {
    static_cast<void>(std::signal(SIGABRT, SIG_DFL));
    body();
    _exit(0);
  }
  auto status = 0;
  if (pid < 0 || waitpid(pid, &status, 0) != pid) {
    return -1;
  }
  return static_cast<int>(static_cast<unsigned>(status) & SIGNAL_BITS);
}

nacar::Task<void> escapingVoid()
{
  static_cast<void>(std::vector<int>{}.at(0));
  co_return;
}

nacar::Task<int> escapingValue()
{
  co_return std::vector<int>{}.at(0);
}
}

TEST_CASE("an exception that leaves a coroutine body aborts")
{
  CHECK(signalOfChild([] { nacar::test::run(escapingVoid()); }) == SIGABRT);
  CHECK(signalOfChild([] {
          static_cast<void>(nacar::test::run(escapingValue()));
        }) == SIGABRT);
}
