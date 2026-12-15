#pragma once

#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace nacar::tz_detail
{
Result<std::string> zoneNameFromWindowsKey(std::wstring_view key);
Result<std::string> utf8FromWideText(std::string_view name,
                                     const std::wstring& wide);
Result<std::optional<std::string>> environmentText(const char* name);
}
