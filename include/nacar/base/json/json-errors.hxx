#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::json_errors
{
inline constexpr ErrorDefinition
    INVALID_JSON{.code = "json.invalid-json",
                 .message = "Invalid JSON text, expected one RFC 8259 value"};

inline constexpr ErrorDefinition
    TOO_LARGE{.code = "json.too-large",
              .message = "JSON text is larger than the maximum size"};

inline constexpr ErrorDefinition
    TOO_DEEP{.code = "json.too-deep",
             .message = "JSON nesting is deeper than the maximum depth"};

inline constexpr ErrorDefinition
    INVALID_UTF8{.code = "json.invalid-utf8",
                 .message = "JSON text or string is not valid UTF-8"};

inline constexpr ErrorDefinition
    NON_FINITE{.code = "json.non-finite",
               .message = "NaN and infinity cannot be written as JSON"};

inline constexpr ErrorDefinition
    WRONG_KIND{.code = "json.wrong-kind",
               .message = "The JSON value has a different kind than expected"};

inline constexpr ErrorDefinition
    MISSING_FIELD{.code = "json.missing-field",
                  .message = "A required member is missing"};

inline constexpr ErrorDefinition
    INTEGER_OUT_OF_RANGE{.code = "json.integer-out-of-range",
                         .message = "The integer does not fit in 64 bits"};

inline constexpr ErrorDefinition
    NUMBER_OUT_OF_RANGE{.code = "json.number-out-of-range",
                        .message = "The number is not representable as a "
                                   "double"};

inline constexpr ErrorDefinition
    INVALID_STATE{.code = "json.invalid-state",
                  .message = "The writer was used out of order"};
}
