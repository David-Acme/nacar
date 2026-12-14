#pragma once

#include <string>
#include <string_view>

namespace nacar
{
std::string_view trimAscii(std::string_view text);
bool equalsIgnoreAsciiCase(std::string_view left, std::string_view right);
std::string toLowerAscii(std::string_view text);
}
