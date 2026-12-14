#pragma once

#include <nacar/base/async/task.hxx>
#include <nacar/base/error/result.hxx>

namespace nacar
{
template <typename T>
async_detail::TaskAwaiter<Result<T>, true> attempt(Task<Result<T>> task)
{
  return async_detail::TaskAwaiter<Result<T>, true>{
      async_detail::TaskAccess<Result<T>>::release(task)};
}
}
