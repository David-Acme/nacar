#pragma once

#include "cli/console.hxx"

#include <span>
#include <string>
#include <string_view>

namespace nacar::cli
{
std::string versionText();

int run(std::span<const std::string_view> arguments, const Console& console);
}
