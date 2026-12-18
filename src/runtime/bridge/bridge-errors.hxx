#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::bridge_errors
{
inline constexpr ErrorDefinition
    NO_ROOT{.code = "bridge.no-root",
            .message = "The program has no visual root element, so the scene "
                       "has no node to take it"};

inline constexpr ErrorDefinition
    MULTIPLE_ROOTS{.code = "bridge.multiple-roots",
                   .message = "The program has more than one visual root "
                              "element, and the scene takes exactly one"};

inline constexpr ErrorDefinition
    UNKNOWN_ELEMENT{.code = "bridge.unknown-element",
                    .message = "The program has no element with this index"};

inline constexpr ErrorDefinition
    UNSUPPORTED_ELEMENT{.code = "bridge.unsupported-element",
                        .message = "This element kind has no scene node yet"};

inline constexpr ErrorDefinition
    NO_NODE{.code = "bridge.no-node",
            .message = "This element is a state, which has no scene node"};
}
