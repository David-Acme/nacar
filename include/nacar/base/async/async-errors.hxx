#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::async_errors
{
inline constexpr ErrorDefinition
    CANCELLED{.code = "async.cancelled",
              .message = "The operation was cancelled before it completed"};
}
