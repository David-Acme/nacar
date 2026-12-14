#pragma once

#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace nacar
{
Result<std::string> normalizeNfc(std::string_view text);
Result<std::string> foldCase(std::string_view text);
}
