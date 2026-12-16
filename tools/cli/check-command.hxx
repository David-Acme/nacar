#pragma once

#include "cli/console.hxx"

#include <cstdint>
#include <istream>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>

namespace nacar::cli
{
inline constexpr std::uintmax_t MAX_MANIFEST_BYTES = 1'048'576;

Result<std::string> readBoundedText(std::istream& input, std::uintmax_t limit);

int runCheck(std::span<const std::string_view> arguments,
             const Console& console);
}
