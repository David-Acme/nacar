#pragma once

#include <nacar/base/async/executor.hxx>

namespace nacar
{
class ExecutorScope final
{
public:
  explicit ExecutorScope(Executor& executor);
  ~ExecutorScope();
  ExecutorScope(const ExecutorScope&) = delete;
  ExecutorScope& operator=(const ExecutorScope&) = delete;
  ExecutorScope(ExecutorScope&&) = delete;
  ExecutorScope& operator=(ExecutorScope&&) = delete;

private:
  Executor* previous_;
};
}
