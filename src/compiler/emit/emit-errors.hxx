#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::emit_errors
{
inline constexpr ErrorDefinition
    PARSE_ERRORS{.code = "emit.parse-errors",
                 .message = "The source has syntax errors, expected a parsed "
                            "tree with no diagnostics"};

inline constexpr ErrorDefinition
    CHECKER_ERRORS{.code = "emit.checker-errors",
                   .message = "The checker reported errors, expected a checked "
                              "model with no diagnostics"};

inline constexpr ErrorDefinition
    HANDLER_NOT_BUILT{.code = "emit.handler-binding",
                      .message = "Handler bindings call a callback, which is "
                                 "not built yet"};

inline constexpr ErrorDefinition
    OPAQUE_READ{.code = "emit.opaque-read",
                .message = "Reads of imported elements and values are not "
                           "built yet"};

inline constexpr ErrorDefinition
    OPAQUE_WRITE{.code = "emit.opaque-write",
                 .message = "Writes to imported elements are not built yet"};

inline constexpr ErrorDefinition
    UNSUPPORTED_TYPE{.code = "emit.unsupported-type",
                     .message = "Values of type instant, date, money or a "
                                "component are not built yet"};

inline constexpr ErrorDefinition
    CALL_NOT_BUILT{.code = "emit.call",
                   .message = "Calls in expressions are not built yet"};

inline constexpr ErrorDefinition
    NOT_A_VALUE{.code = "emit.not-a-value",
                .message = "An element or component is not a value"};

inline constexpr ErrorDefinition
    UNRESOLVED_NAME{.code = "emit.unresolved-name",
                    .message =
                        "A name in a checked expression did not resolve, "
                        "expected the checker to report it"};

inline constexpr ErrorDefinition
    TYPE_MISMATCH{.code = "emit.type-mismatch",
                  .message = "An expression does not have the type of its "
                             "target, expected the checker to report it"};

inline constexpr ErrorDefinition
    DUPLICATE_WRITER{.code = "emit.duplicate-writer",
                     .message = "Two initializers bind one storage group, "
                                "expected at most one"};

inline constexpr ErrorDefinition
    STACK_TOO_DEEP{.code = "emit.stack-too-deep",
                   .message = "An expression needs more stack than the "
                              "bytecode allows"};

inline constexpr ErrorDefinition
    TOO_LARGE{.code = "emit.too-large",
              .message = "The model is larger than the bytecode format allows"};

inline constexpr ErrorDefinition
    INCONSISTENT_INPUT{.code = "emit.inconsistent-input",
                       .message = "The checked model does not match the parsed "
                                  "source"};

inline constexpr ErrorDefinition
    MALFORMED_TREE{.code = "emit.malformed-tree",
                   .message = "A syntax node does not have the shape the "
                              "emitter expects"};

inline constexpr ErrorDefinition
    COMPONENT_INSTANCE{.code = "emit.component-instance",
                       .message = "Component instances are not lowered yet, "
                                  "only root components are"};

inline constexpr ErrorDefinition
    OPAQUE_ELEMENT{.code = "emit.opaque-element",
                   .message = "Imported elements have no catalog kind, so "
                              "they cannot be lowered yet"};

inline constexpr ErrorDefinition
    CONFLICTING_DEFAULTS{.code = "emit.conflicting-defaults",
                         .message = "Catalog properties that share a value "
                                    "have different defaults"};

inline constexpr ErrorDefinition
    TOO_DEEP{.code = "emit.too-deep",
             .message = "An expression nests deeper than the parser allows"};
}
