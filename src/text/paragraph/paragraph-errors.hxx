#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::paragraph_errors
{
inline constexpr ErrorDefinition
    INVALID_UTF8{.code = "text.paragraph.invalid-utf8",
                 .message = "Invalid UTF-8, expected well-formed UTF-8 "
                            "paragraph text"};

inline constexpr ErrorDefinition TEXT_TOO_LONG{
    .code = "text.paragraph.text-too-long",
    .message = "Paragraph too long, expected at most 2147483647 bytes of text"};

inline constexpr ErrorDefinition
    INVALID_WIDTH{.code = "text.paragraph.invalid-width",
                  .message = "Invalid width, expected a finite width in pixels "
                             "from 0 to 1048576"};

inline constexpr ErrorDefinition MULTIPLE_PARAGRAPHS{
    .code = "text.paragraph.multiple-paragraphs",
    .message = "Several paragraphs, expected text with no paragraph separator "
               "before its end"};

inline constexpr ErrorDefinition
    TOO_WIDE{.code = "text.paragraph.too-wide",
             .message = "Paragraph too wide, expected positions that fit in "
                        "32-bit 1/64 pixel units"};

inline constexpr ErrorDefinition
    BIDI_FAILED{.code = "text.paragraph.bidi-failed",
                .message = "Bidi analysis failed, expected memory for the "
                           "paragraph analysis"};

inline constexpr ErrorDefinition OFFSET_OUT_OF_RANGE{
    .code = "text.paragraph.offset-out-of-range",
    .message = "Offset out of range, expected a byte offset from 0 to the "
               "size of the paragraph text"};

inline constexpr ErrorDefinition
    NOT_A_BOUNDARY{.code = "text.paragraph.not-a-boundary",
                   .message = "Not a caret position, expected the start of a "
                              "grapheme cluster or the end of the text"};

inline constexpr ErrorDefinition
    NOT_LAID_OUT{.code = "text.paragraph.not-laid-out",
                 .message = "Layout not laid out, expected a successful "
                            "layoutParagraph call first"};
}
