#pragma once

#include "cli/console.hxx"

#include <span>
#include <string_view>

namespace nacar::cli
{
int runCompile(std::span<const std::string_view> arguments,
               const Console& console);
}
