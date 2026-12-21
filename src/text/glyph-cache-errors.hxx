#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::text_errors
{
inline constexpr ErrorDefinition GLYPH_CACHE_FULL{
    .code = "text.glyph-cache-full",
    .message = "Glyph cache full, expected a page that no glyph of this frame "
               "uses to clear"};
}
