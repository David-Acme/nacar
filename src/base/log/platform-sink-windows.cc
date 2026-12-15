#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <debugapi.h>
#include <limits>
#include <nacar/base/log/level.hxx>
#include <nacar/base/log/log.hxx>
#include <string>
#include <string_view>
#include <stringapiset.h>
#include <winnls.h>

namespace nacar::log::detail
{
namespace
{
std::wstring utf16(const std::string& text)
{
  const auto size = static_cast<int>(
      std::min(text.size(), std::size_t{std::numeric_limits<int>::max()}));
  const auto length =
      MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
  auto wide = std::wstring(static_cast<std::size_t>(length), L'\0');
  static_cast<void>(
      MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(), length));
  return wide;
}
}

void platformEmit(Level, std::string_view text)
{
  OutputDebugStringW(utf16(std::string{text}).c_str());
  static_cast<void>(std::fwrite(text.data(), 1, text.size(), stderr));
}
}
