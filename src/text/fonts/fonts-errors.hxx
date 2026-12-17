#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::text_errors
{
inline constexpr ErrorDefinition BACKEND_UNAVAILABLE{
    .code = "text.backend-unavailable",
    .message = "System font backend unavailable, expected the platform font "
               "library to load and provide every symbol nacar uses"};

inline constexpr ErrorDefinition
    NO_MATCH{.code = "text.no-match",
             .message = "No font matches, expected an installed font for the "
                        "family or the code points"};

inline constexpr ErrorDefinition INVALID_QUERY{
    .code = "text.invalid-query",
    .message = "Invalid font query, expected UTF-8 names, a family for "
               "findFont, a weight from 1 to 1000, a stretch from 50 to 200, "
               "a known slant and 1 to 4096 code points up to U+10FFFF "
               "outside the surrogates"};

inline constexpr ErrorDefinition
    LOOKUP_FAILED{.code = "text.lookup-failed",
                  .message = "Font lookup failed, expected the platform font "
                             "API to return a font with a file path"};

inline constexpr ErrorDefinition TOO_MANY_AXES{
    .code = "text.too-many-axes",
    .message = "Too many font axes, expected at most 16 axis values for one "
               "system font face"};

inline constexpr ErrorDefinition
    FILE_UNREADABLE{.code = "text.font-file-unreadable",
                    .message = "Font file unreadable, expected a file that "
                               "can be mapped for reading"};

inline constexpr ErrorDefinition
    NOT_A_FONT_FILE{.code = "text.font-file-not-a-font",
                    .message = "Not a font file, expected a face that the "
                               "table directory describes"};

inline constexpr ErrorDefinition
    NO_FACES{.code = "text.font-file-no-faces",
             .message = "Font file without faces, expected a font file that "
                        "lists at least one face"};

inline constexpr ErrorDefinition
    FAMILY_UNREADABLE{.code = "text.font-family-unreadable",
                      .message = "Font family unreadable, expected a face that "
                                 "FreeType opens at its index"};

inline constexpr ErrorDefinition
    LIBRARY_INIT_FAILED{.code = "text.font-library-init-failed",
                        .message = "FreeType could not start, expected memory "
                                   "for a font library"};
}
