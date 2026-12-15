#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::plural_pack_errors
{
inline constexpr ErrorDefinition
    MALFORMED_XML{.code = "plural-pack.malformed-xml",
                  .message =
                      "Plural rules XML has an element that is not closed"};

inline constexpr ErrorDefinition MISSING_PLURALS{
    .code = "plural-pack.missing-plurals",
    .message = "Plural rules XML has no plurals element of the expected type"};

inline constexpr ErrorDefinition
    KEY_TOO_LONG{.code = "plural-pack.key-too-long",
                 .message =
                     "Locale identifier is longer than the table key size"};

inline constexpr ErrorDefinition DUPLICATE_LOCALE{
    .code = "plural-pack.duplicate-locale",
    .message = "Locale appears in more than one rule set of the same type"};

inline constexpr ErrorDefinition INVALID_CATEGORY{
    .code = "plural-pack.invalid-category",
    .message = "Plural category is unknown or appears twice in one rule set"};

inline constexpr ErrorDefinition INVALID_RULE{
    .code = "plural-pack.invalid-rule",
    .message = "Plural rule is malformed or uses syntax this generator does "
               "not support"};

inline constexpr ErrorDefinition LIMIT_EXCEEDED{
    .code = "plural-pack.limit-exceeded",
    .message = "Plural rule exceeds the counts the table format allows"};
}
