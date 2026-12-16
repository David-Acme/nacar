#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::font_errors
{
inline constexpr ErrorDefinition
    EMPTY_DATA{.code = "font.empty-data",
               .message =
                   "Empty font data, expected at least one byte of font data"};

inline constexpr ErrorDefinition DATA_TOO_LARGE{
    .code = "font.data-too-large",
    .message = "Font data too large, expected at most 2147483647 bytes"};

inline constexpr ErrorDefinition
    NOT_A_FONT{.code = "font.not-a-font",
               .message =
                   "Not a font, expected TrueType, OpenType or CFF font data"};

inline constexpr ErrorDefinition FACE_INDEX_OUT_OF_RANGE{
    .code = "font.face-index-out-of-range",
    .message = "Face index out of range, expected an index below the number "
               "of faces in the font data"};

inline constexpr ErrorDefinition LIBRARY_INIT_FAILED{
    .code = "font.library-init-failed",
    .message = "FreeType could not start, expected memory for a font library"};

inline constexpr ErrorDefinition INVALID_SIZE{
    .code = "font.invalid-size",
    .message = "Invalid font size, expected a finite size in pixels from 1/64 "
               "to 4096"};

inline constexpr ErrorDefinition TEXT_TOO_LONG{
    .code = "font.text-too-long",
    .message = "Text too long, expected at most 2147483647 bytes in one run"};

inline constexpr ErrorDefinition INVALID_SCRIPT{
    .code = "font.invalid-script",
    .message = "Invalid script tag, expected four letters with an uppercase "
               "first letter, such as Latn"};

inline constexpr ErrorDefinition INVALID_LANGUAGE{
    .code = "font.invalid-language",
    .message = "Invalid language tag, expected a BCP 47 tag of alphanumeric "
               "subtags joined by hyphens"};

inline constexpr ErrorDefinition INVALID_FEATURE{
    .code = "font.invalid-feature",
    .message = "Invalid OpenType feature, expected a tag of four printable "
               "ASCII characters"};

inline constexpr ErrorDefinition
    SHAPE_FAILED{.code = "font.shape-failed",
                 .message =
                     "Shaping failed, expected memory for the shaping buffer"};

inline constexpr ErrorDefinition UNKNOWN_GLYPH{
    .code = "font.unknown-glyph",
    .message = "Unknown glyph, expected a glyph id below the glyph count of "
               "the font"};

inline constexpr ErrorDefinition RASTERIZE_FAILED{
    .code = "font.rasterize-failed",
    .message = "Rasterizing failed, expected the glyph outline to load and "
               "render"};

inline constexpr ErrorDefinition INVALID_SUBPIXEL{
    .code = "font.invalid-subpixel",
    .message = "Invalid subpixel position, expected a quarter-pixel offset "
               "from 0 to 3"};
}
