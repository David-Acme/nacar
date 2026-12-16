#include "gates/source-files.hxx"

#include <string_view>

namespace nacar::gates
{
bool endsWith(std::string_view text, std::string_view suffix)
{
  return text.ends_with(suffix);
}

bool startsWith(std::string_view text, std::string_view prefix)
{
  return text.starts_with(prefix);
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
