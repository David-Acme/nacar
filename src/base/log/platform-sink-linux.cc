#include <cstdio>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <string_view>

namespace nacar::log::detail
{
void platformEmit(Level, std::string_view text)
{
  static_cast<void>(std::fwrite(text.data(), 1, text.size(), stderr));
}
}
