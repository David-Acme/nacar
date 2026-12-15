#pragma once

#include "console.hxx"

#include <cstdint>
#include <span>
#include <string_view>

namespace nacar::cli
{
inline constexpr std::uintmax_t MAX_MANIFEST_BYTES = 1024 * 1024;

int runCheck(std::span<const std::string_view> arguments,
             const Console& console);
}
