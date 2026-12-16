#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::layout_errors
{
inline constexpr ErrorDefinition
    INVALID_STYLE{.code = "layout.invalid-style",
                  .message = "Invalid style, see the field errors for each "
                             "rejected value"};

inline constexpr ErrorDefinition
    INVALID_OPTIONS{.code = "layout.invalid-options",
                    .message = "Invalid layout options, see the field errors"};

inline constexpr ErrorDefinition
    INVALID_NODE{.code = "layout.invalid-node",
                 .message = "The node id does not name a live node of this "
                            "tree"};

inline constexpr ErrorDefinition
    CYCLE{.code = "layout.cycle",
          .message = "A node cannot become a child of itself or of its own "
                     "descendant"};

inline constexpr ErrorDefinition
    ALREADY_ATTACHED{.code = "layout.already-attached",
                     .message = "The child already has a parent, remove it "
                                "first"};

inline constexpr ErrorDefinition
    NOT_CHILD{.code = "layout.not-child",
              .message = "The node is not a child of the given parent"};

inline constexpr ErrorDefinition
    INDEX_OUT_OF_RANGE{.code = "layout.index-out-of-range",
                       .message = "The child index is greater than the number "
                                  "of children"};

inline constexpr ErrorDefinition
    MEASURED_HAS_CHILDREN{.code = "layout.measured-has-children",
                          .message = "A node with a measure function cannot "
                                     "have children"};

inline constexpr ErrorDefinition
    NOT_MEASURED{.code = "layout.not-measured",
                 .message = "Only a node with a measure function can be "
                            "marked dirty by its content"};

inline constexpr ErrorDefinition
    NOT_ROOT{.code = "layout.not-root",
             .message = "Layout must start from a node that has no parent"};

inline constexpr ErrorDefinition
    INVALID_MEASURE{.code = "layout.invalid-measure",
                    .message = "The measure function is empty or returned a "
                               "negative or non-finite size"};

inline constexpr ErrorDefinition NOT_FINITE{.code = "layout.not-finite",
                                            .message =
                                                "The value is NaN or infinite"};

inline constexpr ErrorDefinition NEGATIVE{.code = "layout.negative",
                                          .message =
                                              "The value must not be negative"};

inline constexpr ErrorDefinition
    NOT_POSITIVE{.code = "layout.not-positive",
                 .message = "The value must be greater than zero"};

inline constexpr ErrorDefinition
    UNSUPPORTED_UNIT{.code = "layout.unsupported-unit",
                     .message = "This property does not accept this unit"};

inline constexpr ErrorDefinition
    UNSUPPORTED_VALUE{.code = "layout.unsupported-value",
                      .message = "This property does not accept this value"};

inline constexpr ErrorDefinition
    UNKNOWN_VALUE{.code = "layout.unknown-value",
                  .message = "The value is not one of the listed enumerators"};
}
