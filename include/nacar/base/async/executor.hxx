#pragma once

#include <coroutine>

namespace nacar
{
class Executor
{
public:
  virtual ~Executor() = default;
  virtual void post(std::coroutine_handle<> handle) = 0;
};

Executor* currentExecutor();
}
