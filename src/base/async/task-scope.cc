#include <coroutine>
#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <utility>
#include <vector>

namespace nacar
{
struct TaskScope::WaitIdle
{
  TaskScope& scope;

  bool await_ready() const noexcept { return false; }

  template <typename Promise>
  bool await_suspend(std::coroutine_handle<Promise> waiting)
  {
    const auto lock = std::scoped_lock{scope.mutex_};
    if (scope.active_ == 0) {
      return false;
    }
    scope.waiter_ = &waiting.promise();
    return true;
  }

  void await_resume() const noexcept {}
};

TaskScope::~TaskScope()
{
  if (active() != 0) {
    std::abort();
  }
  reap();
}

void TaskScope::spawn(Executor& executor, Task<void> task)
{
  reap();
  const auto handle = async_detail::TaskAccess<void>::release(task);
  auto& promise = handle.promise();
  promise.owner = this;
  promise.stop = stop_.get_token();
  const auto address = handle.address();
  {
    const auto lock = std::scoped_lock{mutex_};
    ++active_;
    tasks_.emplace(address, async_detail::TaskAccess<void>::adopt(handle));
  }
  executor.post(handle);
}

void TaskScope::requestStop()
{
  stop_.request_stop();
}

std::stop_token TaskScope::stopToken() const
{
  return stop_.get_token();
}

std::size_t TaskScope::active() const
{
  const auto lock = std::scoped_lock{mutex_};
  return active_;
}

Task<void> TaskScope::close()
{
  requestStop();
  return drained();
}

Task<void> TaskScope::drained()
{
  co_await WaitIdle{*this};
}

std::coroutine_handle<> TaskScope::finished(async_detail::PromiseBase& task)
{
  const async_detail::PromiseBase* waiter = nullptr;
  {
    const auto lock = std::scoped_lock{mutex_};
    --active_;
    finished_.push_back(task.self.address());
    if (active_ == 0) {
      waiter = std::exchange(waiter_, nullptr);
    }
  }
  if (waiter == nullptr) {
    return std::noop_coroutine();
  }
  return async_detail::resumeOn(*waiter);
}

void TaskScope::reap()
{
  auto reaped = std::vector<Task<void>>{};
  {
    const auto lock = std::scoped_lock{mutex_};
    for (const auto address : finished_) {
      const auto found = tasks_.find(address);
      reaped.push_back(std::move(found->second));
      tasks_.erase(found);
    }
    finished_.clear();
  }
}
}
