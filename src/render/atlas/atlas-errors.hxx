#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::render_errors
{
inline constexpr ErrorDefinition ATLAS_CONFIG_INVALID{
    .code = "render.atlas-config-invalid",
    .message = "Invalid atlas configuration, expected a power-of-two page size "
               "from 256 to 4096, 1 to 16 pages, a padding from 0 to 32 and a "
               "power-of-two plot size from 64 to the page size with at most "
               "four plots per row"};

inline constexpr ErrorDefinition ATLAS_TOO_LARGE{
    .code = "render.atlas-too-large",
    .message = "Rectangle too large for one atlas plot, expected a width and "
               "height of at most the plot size"};

inline constexpr ErrorDefinition
    ATLAS_FULL{.code = "render.atlas-full",
               .message =
                   "Atlas full, expected a plot to be evicted before the next "
                   "allocation"};

inline constexpr ErrorDefinition ATLAS_INVALID_PAGE{
    .code = "render.atlas-invalid-page",
    .message = "Invalid atlas page or plot, expected a page and plot in use"};

inline constexpr ErrorDefinition ATLAS_INVALID_WRITE{
    .code = "render.atlas-invalid-write",
    .message = "Invalid atlas write, expected a location inside its plot and "
               "pixel rows that cover the location"};
}
