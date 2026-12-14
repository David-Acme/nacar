#pragma once

#include <coroutine>
#include <cstddef>
#include <mutex>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/task.hxx>
#include <stop_token>
#include <unordered_map>
#include <vector>

namespace nacar
{
class TaskScope final
{
public:
  TaskScope() = default;
  TaskScope(const TaskScope&) = delete;
  TaskScope& operator=(const TaskScope&) = delete;
  TaskScope(TaskScope&&) = delete;
  TaskScope& operator=(TaskScope&&) = delete;
  ~TaskScope();

  void spawn(Executor& executor, Task<void> task);
  void requestStop();
  std::stop_token stopToken() const;
  std::size_t active() const;
  Task<void> close();

private:
  friend std::coroutine_handle<>
  async_detail::finishTask(async_detail::PromiseBase& task) noexcept;

  struct WaitIdle;

  std::coroutine_handle<> finished(async_detail::PromiseBase& task);
  void reap();
  Task<void> drained();

  mutable std::mutex mutex_;
  std::size_t active_ = 0;
  std::stop_source stop_;
  std::unordered_map<void*, Task<void>> tasks_;
  std::vector<void*> finished_;
  async_detail::PromiseBase* waiter_ = nullptr;
};
}
