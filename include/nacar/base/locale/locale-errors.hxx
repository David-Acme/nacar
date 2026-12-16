#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::locale_errors
{
inline constexpr ErrorDefinition INVALID_IDENTIFIER{
    .code = "locale.invalid-identifier",
    .message = "Invalid locale identifier, expected a language with an "
               "optional script and region, such as en, sr-Latn or pt_PT"};

inline constexpr ErrorDefinition INVALID_OPERAND{
    .code = "locale.invalid-operand",
    .message = "Invalid plural operand, expected a decimal number such as 1, "
               "-1.50 or 1.2c6 whose exponent is at most 18"};

inline constexpr ErrorDefinition
    INVALID_TABLE{.code = "locale.invalid-table",
                  .message = "Plural rule table is malformed"};

inline constexpr ErrorDefinition UNSUPPORTED_SKELETON{
    .code = "locale.unsupported-skeleton",
    .message = "Unsupported skeleton, use letters without seconds or zones"};

inline constexpr ErrorDefinition INVALID_DIGITS{
    .code = "locale.invalid-digits",
    .message = "Fraction digits must satisfy 0 <= minimum <= maximum <= 18"};

inline constexpr ErrorDefinition
    INVALID_DECIMAL{.code = "locale.invalid-decimal",
                    .message = "Decimal scale must be from 0 to 18"};

inline constexpr ErrorDefinition INVALID_CALENDAR_VALUE{
    .code = "locale.invalid-calendar-value",
    .message = "The date or time is not a valid calendar value from year 0000 "
               "to 9999"};

inline constexpr ErrorDefinition
    BACKEND_UNAVAILABLE{.code = "locale.backend-unavailable",
                        .message =
                            "The platform locale library could not be loaded"};

inline constexpr ErrorDefinition
    FORMAT_FAILED{.code = "locale.format-failed",
                  .message = "The formatter could not format the value"};

inline constexpr ErrorDefinition UNROUNDED_VALUE{
    .code = "locale.unrounded-value",
    .message = "The value has more fraction digits than requested and the "
               "formatter does not round"};
}
