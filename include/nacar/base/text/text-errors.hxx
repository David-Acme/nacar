#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::text_errors
{
inline constexpr ErrorDefinition
    INVALID_UTF8{.code = "text.invalid-utf8",
                 .message = "Invalid UTF-8, expected well-formed UTF-8 text"};

inline constexpr ErrorDefinition INVALID_CODE_POINT{
    .code = "text.invalid-code-point",
    .message = "Invalid code point, expected a Unicode scalar value up to "
               "U+10FFFF outside the surrogates"};

inline constexpr ErrorDefinition
    NORMALIZATION_FAILED{.code = "text.normalization-failed",
                         .message = "Text normalization failed"};
}
