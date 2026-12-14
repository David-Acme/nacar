#pragma once

#include <concepts>
#include <coroutine>
#include <cstdlib>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <stop_token>
#include <tl/expected.hpp>
#include <type_traits>
#include <utility>

namespace nacar
{
class TaskScope;

template <typename T>
class [[nodiscard]] Task;

namespace async_detail
{
template <typename T>
struct IsResult : std::false_type
{
};

template <typename V>
  requires(!std::is_void_v<V>)
V unwrapResult(Result<V>&& result)
{
  return std::move(result).value();
}

inline void unwrapResult(const Result<void>&) {}

template <typename T>
struct IsResult<Result<T>> : std::true_type
{
};

template <typename T>
struct TaskAccess;

struct PromiseBase
{
  bool skippable = false;
  bool propagateErrors = false;
  std::coroutine_handle<> self;
  PromiseBase* awaiter = nullptr;
  std::coroutine_handle<>* slot = nullptr;
  TaskScope* owner = nullptr;
  Executor* executor = nullptr;
  std::stop_token stop;
  std::optional<Error> error;
};

std::coroutine_handle<> finishTask(PromiseBase& task) noexcept;
std::coroutine_handle<> resumeOn(const PromiseBase& promise) noexcept;

struct StartAwaiter
{
  PromiseBase& promise;

  bool await_ready() const noexcept { return false; }
  void await_suspend(std::coroutine_handle<>) const noexcept {}
  void await_resume() const noexcept { promise.executor = currentExecutor(); }
};

struct FinalAwaiter
{
  PromiseBase& promise;

  bool await_ready() const noexcept { return false; }

  std::coroutine_handle<> await_suspend(std::coroutine_handle<>) const noexcept
  {
    return finishTask(promise);
  }

  void await_resume() const noexcept {}
};

template <typename T>
class TaskPromise final : public PromiseBase
{
public:
  static constexpr bool RETURNS_RESULT = IsResult<T>::value;

  TaskPromise() { skippable = IsResult<T>::value; }

  Task<T> get_return_object() noexcept
  {
    const auto handle = std::coroutine_handle<TaskPromise>::from_promise(*this);
    self = handle;
    return TaskAccess<T>::adopt(handle);
  }

  StartAwaiter initial_suspend() noexcept { return StartAwaiter{*this}; }
  FinalAwaiter final_suspend() noexcept { return FinalAwaiter{*this}; }
  void unhandled_exception() noexcept { std::abort(); }

  void return_value(T result)
  {
    if constexpr (IsResult<T>::value) {
      if (!result) {
        error = std::move(result.error());
        return;
      }
    }
    value_.emplace(std::move(result));
  }

  T take()
  {
    if constexpr (IsResult<T>::value) {
      if (error) {
        return tl::unexpected<Error>{*error};
      }
    }
    if (!value_) {
      std::abort();
    }
    return std::move(*value_);
  }

private:
  std::optional<T> value_;
};

template <>
class TaskPromise<void> final : public PromiseBase
{
public:
  static constexpr bool RETURNS_RESULT = false;

  TaskPromise() { skippable = true; }

  Task<void> get_return_object() noexcept;

  StartAwaiter initial_suspend() noexcept { return StartAwaiter{*this}; }
  FinalAwaiter final_suspend() noexcept { return FinalAwaiter{*this}; }
  void unhandled_exception() noexcept { std::abort(); }
  void return_void() {}
};

template <typename T, bool Attempt>
class TaskAwaiter
{
public:
  explicit TaskAwaiter(std::coroutine_handle<TaskPromise<T>> child) noexcept
      : frame_{child}
  {
  }

  TaskAwaiter(const TaskAwaiter&) = delete;
  TaskAwaiter& operator=(const TaskAwaiter&) = delete;
  TaskAwaiter(TaskAwaiter&&) = delete;
  TaskAwaiter& operator=(TaskAwaiter&&) = delete;

  ~TaskAwaiter()
  {
    if (frame_) {
      frame_.destroy();
    }
  }

  bool await_ready() const noexcept { return false; }

  template <typename Promise>
  std::coroutine_handle<> await_suspend(std::coroutine_handle<Promise> awaiting)
  {
    static_assert(std::derived_from<Promise, PromiseBase>,
                  "nacar tasks can only be awaited by nacar tasks");
    constexpr auto PROPAGATES = !Attempt && IsResult<T>::value;
    if constexpr (PROPAGATES) {
      static_assert(Promise::RETURNS_RESULT,
                    "co_await on a Task<Result<...>> needs a Task<Result<...>> "
                    "coroutine; use nacar::attempt to receive the Result");
    }
    PromiseBase& waiting = awaiting.promise();
    PromiseBase& child = childPromise();
    child.awaiter = &waiting;
    child.slot = &frame_;
    child.stop = waiting.stop;
    child.propagateErrors = PROPAGATES;
    return frame_;
  }

  auto await_resume()
  {
    if constexpr (std::is_void_v<T>) {
      return;
    }
    else if constexpr (IsResult<T>::value && !Attempt) {
      return unwrapResult(childPromise().take());
    }
    else {
      return childPromise().take();
    }
  }

private:
  TaskPromise<T>& childPromise() const noexcept
  {
    return std::coroutine_handle<TaskPromise<T>>::from_address(frame_.address())
        .promise();
  }

  std::coroutine_handle<> frame_;
};

template <typename V>
class ResultAwaiter
{
public:
  explicit ResultAwaiter(Result<V> result) noexcept : result_{std::move(result)}
  {
  }

  bool await_ready() const noexcept { return result_.has_value(); }

  template <typename Promise>
  std::coroutine_handle<> await_suspend(std::coroutine_handle<Promise> awaiting)
  {
    static_assert(std::derived_from<Promise, PromiseBase>,
                  "nacar::Result can only be awaited inside a nacar task");
    static_assert(Promise::RETURNS_RESULT,
                  "co_await on a nacar::Result needs a Task<Result<...>> "
                  "coroutine; use nacar::attempt to receive the Result");
    PromiseBase& failing = awaiting.promise();
    failing.error = result_.error();
    return finishTask(failing);
  }

  V await_resume() { return unwrapResult(std::move(result_)); }

private:
  Result<V> result_;
};
}

template <typename T>
class Task
{
public:
  using promise_type = async_detail::TaskPromise<T>;

  Task(Task&& other) noexcept : handle_{std::exchange(other.handle_, nullptr)}
  {
  }

  Task& operator=(Task&& other) noexcept
  {
    if (this != &other) {
      reset();
      handle_ = std::exchange(other.handle_, nullptr);
    }
    return *this;
  }

  Task(const Task&) = delete;
  Task& operator=(const Task&) = delete;

  ~Task() { reset(); }

  async_detail::TaskAwaiter<T, false> operator co_await() && noexcept
  {
    return async_detail::TaskAwaiter<T, false>{std::exchange(handle_, nullptr)};
  }

private:
  template <typename U>
  friend struct async_detail::TaskAccess;
  using Handle = std::coroutine_handle<promise_type>;

  explicit Task(Handle handle) noexcept : handle_{handle} {}

  void reset() noexcept
  {
    if (handle_) {
      handle_.destroy();
      handle_ = nullptr;
    }
  }

  Handle handle_;
};

namespace async_detail
{
template <typename T>
struct TaskAccess
{
  static Task<T> adopt(std::coroutine_handle<TaskPromise<T>> handle) noexcept
  {
    return Task<T>{handle};
  }

  static std::coroutine_handle<TaskPromise<T>> release(Task<T>& task) noexcept
  {
    return std::exchange(task.handle_, nullptr);
  }
};

inline Task<void> TaskPromise<void>::get_return_object() noexcept
{
  const auto handle = std::coroutine_handle<TaskPromise>::from_promise(*this);
  self = handle;
  return TaskAccess<void>::adopt(handle);
}
}

template <typename V>
async_detail::ResultAwaiter<V> operator co_await(Result<V> result) noexcept
{
  return async_detail::ResultAwaiter<V>{std::move(result)};
}
}
