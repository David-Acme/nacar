#include "measure-probe-platform.hxx"

#include <windows.h>

#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <fileapi.h>
#include <limits>
#include <minwindef.h>
#include <optional>
#include <processenv.h>
#include <string>
#include <string_view>
#include <synchapi.h>
#include <winerror.h>
#include <winnt.h>

namespace nacar::measure_probe
{
namespace
{
constexpr auto WAIT_FOREVER = std::numeric_limits<DWORD>::max();
constexpr auto REPORT_VARIABLE = L"NACAR_MEASURE_FD";
constexpr auto QUIT_VARIABLE = L"NACAR_MEASURE_QUIT";
constexpr auto DECIMAL_BASE = 10;

HANDLE& quitEventHandle()
{
  static HANDLE handle = nullptr;
  return handle;
}

std::optional<HANDLE> handleFromEnvironment(const wchar_t* name)
{
  auto text = std::wstring(64U, L'\0');
  const auto length = GetEnvironmentVariableW(name, text.data(), 64U);
  if (length == 0U || length >= 64U) {
    return std::nullopt;
  }
  text.resize(length);
  const auto value = std::wcstoull(text.c_str(), nullptr, DECIMAL_BASE);
  return std::bit_cast<HANDLE>(static_cast<std::uintptr_t>(value));
}
}

bool reportAvailable()
{
  return handleFromEnvironment(REPORT_VARIABLE).has_value();
}

bool writeRecord(std::string_view line)
{
  const auto report = handleFromEnvironment(REPORT_VARIABLE);
  if (!report) {
    return false;
  }
  auto written = DWORD{0};
  return WriteFile(*report, line.data(), static_cast<DWORD>(line.size()),
                   &written, nullptr) != 0 &&
         written == line.size();
}

void installQuitRequest()
{
  quitEventHandle() = handleFromEnvironment(QUIT_VARIABLE).value_or(nullptr);
}

void ignoreQuitRequest()
{
  quitEventHandle() = CreateEventW(nullptr, true, false, nullptr);
}

bool waitForQuitRequest(std::optional<std::chrono::milliseconds> timeout)
{
  const auto wait =
      timeout ? static_cast<DWORD>(timeout->count()) : WAIT_FOREVER;
  return WaitForSingleObject(quitEventHandle(), wait) != WAIT_TIMEOUT;
}
}
