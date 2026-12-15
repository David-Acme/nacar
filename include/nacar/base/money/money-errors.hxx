#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::money_errors
{
inline constexpr ErrorDefinition
    CURRENCY_MISMATCH{.code = "money.currency-mismatch",
                      .message = "Money amounts use different currencies"};

inline constexpr ErrorDefinition
    ARITHMETIC_OVERFLOW{.code = "money.overflow",
                        .message =
                            "Money amount outside the supported 64-bit range"};

inline constexpr ErrorDefinition INVALID_AMOUNT{
    .code = "money.invalid-amount",
    .message = "Invalid amount, expected digits with an optional minus sign "
               "and at most the currency's minor units after a point"};

inline constexpr ErrorDefinition UNKNOWN_CURRENCY{
    .code = "money.unknown-currency",
    .message = "Unknown currency, expected an uppercase ISO 4217 code"};

inline constexpr ErrorDefinition INVALID_CURRENCY{
    .code = "money.invalid-currency",
    .message = "Invalid currency, minor units must be between 0 and 18"};

inline constexpr ErrorDefinition INVALID_RATIO{
    .code = "money.invalid-ratio",
    .message = "Invalid ratio, the denominator must be greater than zero"};

inline constexpr ErrorDefinition INVALID_WEIGHTS{
    .code = "money.invalid-weights",
    .message = "Invalid weights, expected at least one non-negative weight "
               "and a positive sum"};
}
