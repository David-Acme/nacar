#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::scene_errors
{
inline constexpr ErrorDefinition
    INVALID_NODE{.code = "scene.invalid-node",
                 .message = "The node handle is stale, was removed, or was "
                            "never issued by this scene"};

inline constexpr ErrorDefinition
    ROOT_FIXED{.code = "scene.root-fixed",
               .message = "The root cannot be removed or moved"};

inline constexpr ErrorDefinition
    ALREADY_ATTACHED{.code = "scene.already-attached",
                     .message = "The node already has a parent, move it with "
                                "reparent"};

inline constexpr ErrorDefinition
    CYCLE{.code = "scene.cycle",
          .message = "A node cannot become a child of itself or of its own "
                     "descendant"};

inline constexpr ErrorDefinition
    NO_PARENT{.code = "scene.no-parent",
              .message = "The sibling has no parent, so there is no place to "
                         "insert the child"};

inline constexpr ErrorDefinition
    WRONG_KIND{.code = "scene.wrong-kind",
               .message = "This property does not apply to this kind of node"};

inline constexpr ErrorDefinition
    INVALID_VALUE{.code = "scene.invalid-value",
                  .message = "A paint value is NaN, infinite or out of range"};

inline constexpr ErrorDefinition
    INVALID_EXTENT{.code = "scene.invalid-extent",
                   .message = "The paint extent function is empty, or it "
                              "returned a non-finite extent"};

inline constexpr ErrorDefinition
    INVALID_VIEWPORT{.code = "scene.invalid-viewport",
                     .message = "The viewport width and height must be finite "
                                "and not negative"};
}
