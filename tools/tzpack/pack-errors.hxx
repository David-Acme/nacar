#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::pack_errors
{
inline constexpr ErrorDefinition
    INVALID_VERSION{.code = "pack.invalid-version",
                    .message = "Invalid tzdata version, expected 1 to 5 "
                               "lower case letters or digits"};

inline constexpr ErrorDefinition
    UNREADABLE_TREE{.code = "pack.unreadable-tree",
                    .message = "Zone directory tree cannot be read"};

inline constexpr ErrorDefinition
    UNREADABLE_FILE{.code = "pack.unreadable-file",
                    .message = "Zone file cannot be read"};

inline constexpr ErrorDefinition
    EMPTY_TREE{.code = "pack.empty-tree",
               .message = "Zone directory tree has no zone files"};

inline constexpr ErrorDefinition
    INVALID_ZONE_NAME{.code = "pack.invalid-zone-name",
                      .message =
                          "Zone file name is not a valid IANA zone name"};

inline constexpr ErrorDefinition
    LINK_OUTSIDE_TREE{.code = "pack.link-outside-tree",
                      .message = "Zone link points outside the zone tree"};

inline constexpr ErrorDefinition
    INVALID_ZONE_FILE{.code = "pack.invalid-zone-file",
                      .message =
                          "Zone file does not start with the TZif magic"};

inline constexpr ErrorDefinition
    TOO_LARGE{.code = "pack.too-large",
              .message =
                  "Packed tzdata exceeds the 32-bit offsets of the format"};
}
