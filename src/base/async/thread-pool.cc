#include "base/async/executor-scope.hxx"

#include <algorithm>
#include <coroutine>
#include <cstddef>
#include <mutex>
#include <nacar/base/async/thread-pool.hxx>

namespace nacar
{
ThreadPool::ThreadPool(std::size_t threads)
{
  for (auto index = std::size_t{0}; index < std::max(threads, std::size_t{1});
       ++index) {
    workers_.emplace_back([this] { work(); });
  }
}

ThreadPool::~ThreadPool()
{
  const auto lock = std::scoped_lock{mutex_};
  stopping_ = true;
  ready_.notify_all();
}

void ThreadPool::post(std::coroutine_handle<> handle)
{
  const auto lock = std::scoped_lock{mutex_};
  queue_.push_back(handle);
  ready_.notify_one();
}

void ThreadPool::work()
{
  for (;;) {
    auto lock = std::unique_lock{mutex_};
    ready_.wait(lock, [this] { return !queue_.empty() || stopping_; });
    if (queue_.empty()) {
      return;
    }
    const auto handle = queue_.front();
    queue_.pop_front();
    lock.unlock();
    const auto scope = ExecutorScope{*this};
    handle.resume();
  }
}
}
