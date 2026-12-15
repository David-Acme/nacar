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
}
