#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::time_errors
{
inline constexpr ErrorDefinition INVALID_DATE{
    .code = "time.invalid-date",
    .message =
        "Invalid date, expected YYYY-MM-DD from 0000-01-01 to 9999-12-31"};

inline constexpr ErrorDefinition NONEXISTENT_LOCAL_TIME{
    .code = "time.nonexistent-local-time",
    .message = "Local time skipped by a daylight saving change"};

inline constexpr ErrorDefinition INVALID_INSTANT{
    .code = "time.invalid-instant",
    .message = "Invalid instant, expected ISO 8601 with Z or a +HH:MM offset"};

inline constexpr ErrorDefinition INSTANT_OUT_OF_RANGE{
    .code = "time.instant-out-of-range",
    .message = "Instant outside the supported range 0000-01-01 to 9999-12-31"};

inline constexpr ErrorDefinition
    INVALID_TIME{.code = "time.invalid-time",
                 .message = "Invalid time, expected HH:MM from 00:00 to 23:59"};

inline constexpr ErrorDefinition
    AMBIGUOUS_LOCAL_TIME{.code = "time.ambiguous-local-time",
                         .message =
                             "Local time repeated by a daylight saving change"};

inline constexpr ErrorDefinition
    UNKNOWN_TIME_ZONE{.code = "time.unknown-time-zone",
                      .message = "Unknown IANA time zone name"};

inline constexpr ErrorDefinition
    INVALID_TZIF{.code = "time.invalid-tzif",
                 .message = "Invalid TZif time zone data"};

inline constexpr ErrorDefinition
    INVALID_PACKED_TZDATA{.code = "time.invalid-packed-tzdata",
                          .message = "Invalid packed time zone database"};

inline constexpr ErrorDefinition
    TZDATA_UNAVAILABLE{.code = "time.tzdata-unavailable",
                       .message = "Time zone data or the current time zone is "
                                  "unavailable"};

inline constexpr ErrorDefinition
    INVALID_TIME_ZONE_NAME{.code = "time.invalid-time-zone-name",
                           .message = "Invalid IANA time zone name"};

inline constexpr ErrorDefinition
    INVALID_TZ_RULE{.code = "time.invalid-tz-rule",
                    .message = "Invalid POSIX TZ rule in a TZif footer"};
}
