#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::id_errors
{
inline constexpr ErrorDefinition INVALID_UUID{
    .code = "id.invalid-uuid",
    .message = "Invalid UUID, expected 8-4-4-4-12 hexadecimal digits with the "
               "RFC 9562 variant"};

inline constexpr ErrorDefinition NOT_VERSION_7{.code = "id.not-version-7",
                                               .message =
                                                   "UUID is not version 7"};
}
