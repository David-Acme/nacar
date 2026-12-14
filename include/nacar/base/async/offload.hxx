#pragma once

#include <coroutine>
#include <functional>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/task.hxx>
#include <type_traits>
#include <utility>

namespace nacar
{
namespace async_detail
{
class HopAwaiter
{
public:
  explicit HopAwaiter(std::reference_wrapper<Executor> executor) noexcept
      : executor_{executor}
  {
  }

  bool await_ready() const noexcept { return false; }

  void await_suspend(std::coroutine_handle<> handle) const
  {
    executor_.get().post(handle);
  }

  void await_resume() const noexcept {}

private:
  std::reference_wrapper<Executor> executor_;
};

template <typename Function>
struct OffloadResult
{
  using type = std::invoke_result_t<Function>;
  static_assert(!std::is_reference_v<type>,
                "offload returns its result by value; the function must not "
                "return a reference");
};

template <typename Function>
Task<std::invoke_result_t<Function>>
offloadTask(std::reference_wrapper<Executor> executor, Function function)
{
  co_await HopAwaiter{executor};
  if constexpr (std::is_void_v<std::invoke_result_t<Function>>) {
    function();
  }
  else {
    co_return function();
  }
}
}

template <typename Function>
Task<typename async_detail::OffloadResult<Function>::type>
offload(Executor& executor, Function function)
{
  return async_detail::offloadTask(std::ref(executor), std::move(function));
}
}
