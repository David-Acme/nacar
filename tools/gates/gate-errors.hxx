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
    .message = "Unknown gate, expected comments, banned, layout, log-content, "
               "licenses, abi, deps or includes"};

inline constexpr ErrorDefinition
    UNSUPPORTED_DECLARATION{.code = "gate.unsupported-declaration",
                            .message = "Declaration form not supported by the "
                                       "ABI list, see "
                                       "docs/reference/gates/abi.md"};

inline constexpr ErrorDefinition
    UNREADABLE_DIRECTORY{.code = "gate.unreadable-directory",
                         .message = "Directory cannot be read"};

inline constexpr ErrorDefinition
    BUDGET_FILE_INVALID{.code = "gate.budget-file-invalid",
                        .message = "Budgets file is invalid, see "
                                   "docs/reference/gates/size.md"};

inline constexpr ErrorDefinition
    UNKNOWN_BUDGET_KIND{.code = "gate.unknown-budget-kind",
                        .message = "Unknown budget kind, expected instructions "
                                   "or wall-clock"};

inline constexpr ErrorDefinition
    BUILD_MISSING{.code = "gate.build-missing",
                  .message =
                      "A build output that the gate measures is missing, "
                      "build the release targets first"};

inline constexpr ErrorDefinition
    MEASUREMENT_FAILED{.code = "gate.measurement-failed",
                       .message = "A measurement tool or benchmark failed"};

inline constexpr ErrorDefinition
    MALFORMED_METRIC{.code = "gate.malformed-metric",
                     .message = "A benchmark wrote a metric line that is not "
                                "'name value unit'"};

inline constexpr ErrorDefinition
    UNSUPPORTED_PLATFORM{.code = "gate.unsupported-platform",
                         .message = "This host does not measure sizes or "
                                    "timings"};

inline constexpr ErrorDefinition
    CACHEGRIND_SUMMARY_INVALID{.code = "gate.cachegrind-summary-invalid",
                               .message = "Cachegrind did not write a valid "
                                          "summary of instructions"};

inline constexpr ErrorDefinition
    TOO_FEW_RUNS{.code = "gate.too-few-runs",
                 .message = "A comparison needs at least 8 runs on each side"};
}
