#pragma once

#include <chrono>
#include <condition_variable>
#include <coroutine>
#include <cstddef>
#include <deque>
#include <mutex>
#include <nacar/base/async/executor.hxx>

namespace nacar
{
class ManualExecutor final : public Executor
{
public:
  void post(std::coroutine_handle<> handle) override;
  bool runOne();
  std::size_t runAll();
  bool waitAndRunOne(std::chrono::milliseconds timeout);

private:
  std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<std::coroutine_handle<>> queue_;
};
}
