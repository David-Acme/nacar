#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::syntax_errors
{
inline constexpr ErrorDefinition
    SOURCE_TOO_LARGE{.code = "syntax.source-too-large",
                     .message = "Source text is larger than the maximum size"};

inline constexpr ErrorDefinition
    TOKEN_TOO_LONG{.code = "syntax.token-too-long",
                   .message = "Token is longer than the maximum token length"};

inline constexpr ErrorDefinition
    UNEXPECTED_CHARACTER{.code = "syntax.unexpected-character",
                         .message = "Unexpected character outside a string or "
                                    "comment"};

inline constexpr ErrorDefinition
    INVALID_UTF8{.code = "syntax.invalid-utf8",
                 .message = "Source text is not valid UTF-8"};

inline constexpr ErrorDefinition
    UNTERMINATED_STRING{.code = "syntax.unterminated-string",
                        .message = "String literal is not closed before the "
                                   "end of its line"};

inline constexpr ErrorDefinition
    INVALID_ESCAPE{.code = "syntax.invalid-escape",
                   .message = "Unknown escape in a string literal, expected "
                              "a double quote or a backslash after the "
                              "backslash"};

inline constexpr ErrorDefinition
    UNTERMINATED_COMMENT{.code = "syntax.unterminated-comment",
                         .message = "Block comment is not closed before the "
                                    "end of the source"};

inline constexpr ErrorDefinition
    OFFSET_OUT_OF_RANGE{.code = "syntax.offset-out-of-range",
                        .message = "Offset or range is outside the source"};

inline constexpr ErrorDefinition
    UNBALANCED_BUILDER{.code = "syntax.unbalanced-builder",
                       .message = "The tree builder has unopened or unclosed "
                                  "nodes, or no single root"};

inline constexpr ErrorDefinition
    LEXEME_MISMATCH{.code = "syntax.lexeme-mismatch",
                    .message = "The lexemes do not reproduce the source text"};

inline constexpr ErrorDefinition
    EXPECTED_NAME{.code = "syntax.expected-name",
                  .message = "Expected a name that is not a keyword"};

inline constexpr ErrorDefinition
    EXPECTED_TOKEN{.code = "syntax.expected-token",
                   .message = "Expected a token that the grammar requires "
                              "here"};

inline constexpr ErrorDefinition
    EXPECTED_EXPRESSION{.code = "syntax.expected-expression",
                        .message = "Expected an expression"};

inline constexpr ErrorDefinition
    UNCLOSED_BLOCK{.code = "syntax.unclosed-block",
                   .message = "Block is not closed before the next declaration "
                              "or the end of the file"};

inline constexpr ErrorDefinition
    UNEXPECTED_TOKEN{.code = "syntax.unexpected-token",
                     .message = "Unexpected token where a declaration or a "
                                "member was expected"};

inline constexpr ErrorDefinition
    NESTING_TOO_DEEP{.code = "syntax.nesting-too-deep",
                     .message = "Nesting is deeper than the maximum depth"};
}
