#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::render_gpu_errors
{
inline constexpr ErrorDefinition MASK_UNSUPPORTED{
    .code = "render-gpu.mask-unsupported",
    .message = "The GPU renderer does not draw mask primitives yet; mask "
               "support waits for the glyph atlas"};
}
