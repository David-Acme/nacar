#include "base/async/executor-scope.hxx"

#include <coroutine>
#include <cstddef>
#include <mutex>
#include <nacar/base/async/manual-executor.hxx>

namespace nacar
{
void ManualExecutor::post(std::coroutine_handle<> handle)
{
  const auto lock = std::scoped_lock{mutex_};
  queue_.push_back(handle);
  ready_.notify_one();
}

bool ManualExecutor::runOne()
{
  return waitAndRunOne(std::chrono::milliseconds{0});
}

std::size_t ManualExecutor::runAll()
{
  auto count = std::size_t{0};
  while (runOne()) {
    ++count;
  }
  return count;
}

bool ManualExecutor::waitAndRunOne(std::chrono::milliseconds timeout)
{
  auto lock = std::unique_lock{mutex_};
  ready_.wait_for(lock, timeout, [this] { return !queue_.empty(); });
  if (queue_.empty()) {
    return false;
  }
  const auto handle = queue_.front();
  queue_.pop_front();
  lock.unlock();
  const auto scope = ExecutorScope{*this};
  handle.resume();
  return true;
}
}
