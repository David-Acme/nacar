#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::gate_errors
{
inline constexpr ErrorDefinition
    UNTERMINATED_COMMENT{.code = "gate.unterminated-comment",
                         .message = "Unterminated block comment"};

inline constexpr ErrorDefinition
    UNTERMINATED_LITERAL{.code = "gate.unterminated-literal",
                         .message = "Unterminated string or character literal"};

inline constexpr ErrorDefinition
    INVALID_RAW_DELIMITER{.code = "gate.invalid-raw-delimiter",
                          .message = "Invalid raw string literal delimiter"};

inline constexpr ErrorDefinition UNREADABLE_FILE{.code = "gate.unreadable-file",
                                                 .message =
                                                     "File cannot be read"};

inline constexpr ErrorDefinition UNKNOWN_GATE{
    .code = "gate.unknown-gate",
    .message =
        "Unknown gate, expected comments, banned, layout, log-content or "
        "licenses"};

inline constexpr ErrorDefinition
    UNREADABLE_DIRECTORY{.code = "gate.unreadable-directory",
                         .message = "Directory cannot be read"};
}
