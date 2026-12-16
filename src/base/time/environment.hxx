#pragma once

#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>

namespace nacar::tz_detail
{
Result<std::optional<std::string>> environmentText(const char* name);
}
