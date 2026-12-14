#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::validate_errors
{
inline constexpr ErrorDefinition
    INVALID_FIELDS{.code = "validate.invalid-fields",
                   .message = "One or more fields are invalid"};

inline constexpr ErrorDefinition EMPTY{.code = "validate.empty",
                                       .message = "Must not be empty"};

inline constexpr ErrorDefinition
    BLANK{.code = "validate.blank",
          .message = "Must contain text that is not whitespace"};

inline constexpr ErrorDefinition INVALID_TEXT{.code = "validate.invalid-text",
                                              .message =
                                                  "Text is not valid UTF-8"};

inline constexpr ErrorDefinition
    TOO_SHORT{.code = "validate.too-short",
              .message = "Shorter than the minimum length"};

inline constexpr ErrorDefinition TOO_LONG{.code = "validate.too-long",
                                          .message =
                                              "Longer than the maximum length"};

inline constexpr ErrorDefinition
    WRONG_LENGTH{.code = "validate.wrong-length",
                 .message = "Does not have the required length"};

inline constexpr ErrorDefinition INVALID_EMAIL{.code = "validate.invalid-email",
                                               .message =
                                                   "Invalid e-mail address"};

inline constexpr ErrorDefinition OUT_OF_RANGE{.code = "validate.out-of-range",
                                              .message =
                                                  "Outside the allowed range"};
}
