#include "base/time/environment.hxx"
#include "base/time/tz-source-windows.hxx"

#include <windows.h>

#include <cstddef>
#include <errhandlingapi.h>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <processenv.h>
#include <string>
#include <string_view>
#include <stringapiset.h>
#include <tl/expected.hpp>
#include <utility>
#include <winerror.h>
#include <winnls.h>

namespace nacar::tz_detail
{
namespace
{
std::optional<std::wstring> wideFromUtf8(const char* text)
{
  const auto length =
      MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
  if (length <= 0) {
    return std::nullopt;
  }
  auto wide = std::wstring(static_cast<std::size_t>(length), L'\0');
  if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide.data(),
                          length) == 0) {
    return std::nullopt;
  }
  wide.pop_back();
  return wide;
}

std::optional<std::string> utf8FromWide(const std::wstring& wide)
{
  if (wide.empty()) {
    return std::string{};
  }
  const auto size = static_cast<int>(wide.size());
  const auto length =
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), size,
                          nullptr, 0, nullptr, nullptr);
  if (length <= 0) {
    return std::nullopt;
  }
  auto text = std::string(static_cast<std::size_t>(length), '\0');
  if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), size,
                          text.data(), length, nullptr, nullptr) == 0) {
    return std::nullopt;
  }
  return text;
}
}

Result<std::string> utf8FromWideText(std::string_view name,
                                     const std::wstring& wide)
{
  auto text = utf8FromWide(wide);
  if (!text) {
    return fail(time_errors::INVALID_TIME_ZONE_NAME,
                std::string{name} + " is not valid UTF-16");
  }
  return std::move(*text);
}

Result<std::optional<std::string>> environmentText(const char* name)
{
  const auto key = wideFromUtf8(name);
  if (!key) {
    return std::nullopt;
  }
  auto capacity = GetEnvironmentVariableW(key->c_str(), nullptr, 0);
  if (capacity == 0) {
    return std::nullopt;
  }
  while (true) {
    auto wide = std::wstring(capacity, L'\0');
    SetLastError(ERROR_SUCCESS);
    const auto copied =
        GetEnvironmentVariableW(key->c_str(), wide.data(), capacity);
    if (copied == 0) {
      if (GetLastError() != ERROR_SUCCESS) {
        return std::nullopt;
      }
      return std::string{};
    }
    if (copied < capacity) {
      wide.resize(copied);
      auto text = utf8FromWideText(name, wide);
      if (!text) {
        return tl::unexpected{text.error()};
      }
      return std::optional<std::string>{std::move(*text)};
    }
    capacity = copied;
  }
}

std::optional<std::string> environmentValue(const char* name)
{
  return environmentText(name).value_or(std::nullopt);
}
}
