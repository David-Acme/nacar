#pragma once

#include <chrono>
#include <functional>
#include <nacar/base/async/attempt.hxx>
#include <nacar/base/async/manual-executor.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <optional>
#include <type_traits>
#include <utility>

namespace nacar::test
{
namespace run_detail
{
inline constexpr auto WAIT_INTERVAL = std::chrono::milliseconds{10};

template <typename T>
struct Outcome
{
  std::optional<T> value;
};

template <>
struct Outcome<void>
{
};

template <typename T>
Task<void> collect(Task<T> task,
                   [[maybe_unused]] std::reference_wrapper<Outcome<T>> outcome)
{
  if constexpr (std::is_void_v<T>) {
    co_await std::move(task);
  }
  else if constexpr (async_detail::IsResult<T>::value) {
    outcome.get().value.emplace(co_await attempt(std::move(task)));
  }
  else {
    outcome.get().value.emplace(co_await std::move(task));
  }
}
}

template <typename T>
T run(Task<T> task)
{
  auto outcome = run_detail::Outcome<T>{};
  auto executor = ManualExecutor{};
  auto scope = TaskScope{};
  scope.spawn(executor,
              run_detail::collect(std::move(task), std::ref(outcome)));
  if constexpr (std::is_void_v<T>) {
    while (scope.active() != 0) {
      executor.waitAndRunOne(run_detail::WAIT_INTERVAL);
    }
    return;
  }
  else {
    while (!outcome.value.has_value()) {
      executor.waitAndRunOne(run_detail::WAIT_INTERVAL);
    }
    return std::move(*outcome.value);
  }
}
}
