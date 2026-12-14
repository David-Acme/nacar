#include "base/async/executor-scope.hxx"

#include <nacar/base/async/executor.hxx>
#include <utility>

namespace nacar
{
namespace
{
Executor*& runningSlot()
{
  thread_local Executor* running = nullptr;
  return running;
}
}

Executor* currentExecutor()
{
  return runningSlot();
}

ExecutorScope::ExecutorScope(Executor& executor)
    : previous_{std::exchange(runningSlot(), &executor)}
{
}

ExecutorScope::~ExecutorScope()
{
  runningSlot() = previous_;
}
}
