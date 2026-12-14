#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::time_errors
{
inline constexpr ErrorDefinition
    INVALID_DATE{.code = "time.invalid-date",
                 .message = "Invalid date, expected YYYY-MM-DD"};

inline constexpr ErrorDefinition NONEXISTENT_LOCAL_TIME{
    .code = "time.nonexistent-local-time",
    .message = "Local time skipped by a daylight saving change"};

inline constexpr ErrorDefinition INVALID_INSTANT{
    .code = "time.invalid-instant",
    .message = "Invalid instant, expected ISO 8601 with Z or a +HH:MM offset"};
}
