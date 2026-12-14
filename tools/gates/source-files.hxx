#pragma once

#include <string_view>

namespace nacar::gates
{
bool endsWith(std::string_view text, std::string_view suffix);
bool startsWith(std::string_view text, std::string_view prefix);
bool isCppPath(std::string_view path);
bool isCmakePath(std::string_view path);
}
