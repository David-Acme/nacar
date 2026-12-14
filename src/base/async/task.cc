#include <coroutine>
#include <nacar/base/async/async-errors.hxx>
#include <nacar/base/async/executor.hxx>
#include <nacar/base/async/task-scope.hxx>
#include <nacar/base/async/task.hxx>
#include <nacar/base/error/error-definition.hxx>

namespace nacar::async_detail
{
std::coroutine_handle<> resumeOn(const PromiseBase& promise) noexcept
{
  if (promise.executor != nullptr && promise.executor != currentExecutor()) {
    promise.executor->post(promise.self);
    return std::noop_coroutine();
  }
  return promise.self;
}

std::coroutine_handle<> finishTask(PromiseBase& task) noexcept
{
  auto* current = &task;
  for (;;) {
    auto* awaiter = current->awaiter;
    if (awaiter == nullptr) {
      return current->owner->finished(*current);
    }
    if (current->propagateErrors && current->error) {
      awaiter->error = current->error;
    }
    else if (awaiter->skippable && awaiter->stop.stop_requested()) {
      awaiter->error = Error{.definition = &async_errors::CANCELLED,
                             .detail = {},
                             .fields = {}};
    }
    else {
      return resumeOn(*awaiter);
    }
    *current->slot = nullptr;
    current->self.destroy();
    current = awaiter;
  }
}
}
