#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::render_errors
{
inline constexpr ErrorDefinition INVALID_TARGET{
    .code = "render.invalid-target",
    .message = "Invalid target, the stride must hold a row of RGBA pixels and "
               "the buffer must hold every row"};

inline constexpr ErrorDefinition INVALID_REFERENCE{
    .code = "render.invalid-reference",
    .message = "A primitive refers to a record or gradient stop that does not "
               "exist"};

inline constexpr ErrorDefinition INVALID_MASK{
    .code = "render.invalid-mask",
    .message = "Invalid mask, the stride must hold a row of the width and the "
               "buffer must hold every row"};

inline constexpr ErrorDefinition INVALID_GRADIENT{
    .code = "render.invalid-gradient",
    .message = "Invalid gradient, a linear gradient needs two distinct points "
               "and a radial gradient needs a positive radius"};

inline constexpr ErrorDefinition NON_FINITE{
    .code = "render.non-finite",
    .message = "A coordinate, size, radius, width, offset or angle is not a "
               "finite number"};

inline constexpr ErrorDefinition
    NEGATIVE_SIZE{.code = "render.negative-size",
                  .message = "A width or height is negative"};

inline constexpr ErrorDefinition
    NEGATIVE_RADIUS{.code = "render.negative-radius",
                    .message = "A corner radius is negative"};

inline constexpr ErrorDefinition RADIUS_TOO_LARGE{
    .code = "render.radius-too-large",
    .message = "A corner radius is larger than half of the shorter side"};

inline constexpr ErrorDefinition
    NEGATIVE_BORDER{.code = "render.negative-border",
                    .message = "A border width is negative"};

inline constexpr ErrorDefinition
    NEGATIVE_BLUR{.code = "render.negative-blur",
                  .message = "A shadow blur radius is negative"};

inline constexpr ErrorDefinition
    TOO_FEW_STOPS{.code = "render.too-few-stops",
                  .message = "A gradient needs at least two stops"};

inline constexpr ErrorDefinition STOP_OUT_OF_RANGE{
    .code = "render.stop-out-of-range",
    .message = "A gradient stop offset is outside the range from 0 to 1"};

inline constexpr ErrorDefinition
    UNSORTED_STOPS{.code = "render.unsorted-stops",
                   .message = "Gradient stop offsets must not decrease"};
}
