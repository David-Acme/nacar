#include "source-files.hxx"
#include <string_view>

namespace nacar::gates
{
bool endsWith(std::string_view text, std::string_view suffix)
{
  return text.size() >= suffix.size() &&
         text.substr(text.size() - suffix.size()) == suffix;
}

bool startsWith(std::string_view text, std::string_view prefix)
{
  return text.substr(0, prefix.size()) == prefix;
}

bool isCppPath(std::string_view path)
{
  return endsWith(path, ".c") || endsWith(path, ".cc") ||
         endsWith(path, ".h") || endsWith(path, ".hxx") ||
         endsWith(path, ".hxx.in");
}

bool isCmakePath(std::string_view path)
{
  const auto name = path.substr(path.find_last_of('/') + 1);
  return name == "CMakeLists.txt" || endsWith(name, ".cmake");
}
}
