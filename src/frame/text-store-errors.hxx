#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::frame_errors
{
inline constexpr ErrorDefinition
    UNKNOWN_FONT{.code = "frame.unknown-font",
                 .message = "The font id was not issued by this text store"};

inline constexpr ErrorDefinition
    INVALID_TEXT_SIZE{.code = "frame.invalid-text-size",
                      .message = "The text size must be a finite number of dp "
                                 "from 1 to 1024"};
}
