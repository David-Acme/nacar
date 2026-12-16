#pragma once

#include "cli/console.hxx"

#include <cstdint>
#include <span>
#include <string_view>

namespace nacar::cli
{
inline constexpr std::uintmax_t MAX_MANIFEST_BYTES = 1'048'576;

int runCheck(std::span<const std::string_view> arguments,
             const Console& console);
}
