#pragma once

#include <optional>
#include <string>

namespace nacar::tz_detail
{
std::optional<std::string> environmentValue(const char* name);
}
