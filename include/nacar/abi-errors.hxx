#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::abi_errors
{
inline constexpr ErrorDefinition
    NULL_ARGUMENT{.code = "abi.null-argument",
                  .message = "A required pointer argument is null"};

inline constexpr ErrorDefinition
    STRUCT_TOO_SMALL{.code = "abi.struct-too-small",
                     .message =
                         "struct_size is smaller than the descriptor it names"};

inline constexpr ErrorDefinition INVALID_APP_ID{
    .code = "abi.invalid-app-id",
    .message = "Invalid app id, expected reverse-DNS like dev.nacar.app"};

inline constexpr ErrorDefinition
    UNKNOWN_ERROR{.code = "abi.unknown-error",
                  .message = "Unknown error reported by the nacar runtime"};
}
