#include "base/time/tz-source.hxx"

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <handleapi.h>
#include <libloaderapi.h>
#include <minwindef.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <processenv.h>
#include <processthreadsapi.h>
#include <string_view>
#include <synchapi.h>
#include <winbase.h>

namespace
{
constexpr std::string_view ZONE_NAME = "Asia/Tokyo";
constexpr std::string_view LOAD_LINE = "loadZoneData: INVALID_TIME_ZONE_NAME\n";
constexpr std::string_view SYSTEM_LINE =
    "findSystemTimeZone: INVALID_TIME_ZONE_NAME\n";
constexpr wchar_t LONE_SURROGATE = static_cast<wchar_t>(0xD800);
constexpr std::wstring_view DEFAULT_SYSTEM_ROOT = L"C:\\Windows";
constexpr DWORD MAX_EXECUTABLE_LENGTH = 32768;
constexpr std::size_t BLOCK_CAPACITY = 512;
constexpr std::size_t COMMAND_CAPACITY = MAX_EXECUTABLE_LENGTH + 256;
constexpr DWORD CHILD_TIMEOUT_MS = 60000;
constexpr int CHILD_MATCHED = 0;
constexpr int CHILD_SUCCEEDED = 1;
constexpr int CHILD_OTHER_ERROR = 2;
constexpr int CHILD_NOT_RUN = -1;
constexpr int CHILD_TIMED_OUT = -2;

void report(std::string_view line)
{
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stdout));
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stderr));
}

bool appendUnit(wchar_t* buffer, std::size_t capacity, std::size_t& size,
                wchar_t unit)
{
  if (size + 1 >= capacity) {
    return false;
  }
  buffer[size] = unit;
  ++size;
  return true;
}

bool append(wchar_t* buffer, std::size_t capacity, std::size_t& size,
            const wchar_t* text)
{
  for (; *text != L'\0'; ++text) {
    if (!appendUnit(buffer, capacity, size, *text)) {
      return false;
    }
  }
  return true;
}

const wchar_t* systemRoot(std::array<wchar_t, MAX_PATH>& root)
{
  const auto length =
      GetEnvironmentVariableW(L"SystemRoot", root.data(), MAX_PATH);
  if (length == 0 || length >= MAX_PATH) {
    return DEFAULT_SYSTEM_ROOT.data();
  }
  return root.data();
}

bool loneSurrogateEnvironment(std::array<wchar_t, BLOCK_CAPACITY>& block)
{
  auto root = std::array<wchar_t, MAX_PATH>{};
  auto size = std::size_t{0};
  wchar_t* const data = block.data();
  return append(data, BLOCK_CAPACITY, size, L"TZ=") &&
         appendUnit(data, BLOCK_CAPACITY, size, LONE_SURROGATE) &&
         appendUnit(data, BLOCK_CAPACITY, size, L'\0') &&
         append(data, BLOCK_CAPACITY, size, L"SystemRoot=") &&
         append(data, BLOCK_CAPACITY, size, systemRoot(root)) &&
         appendUnit(data, BLOCK_CAPACITY, size, L'\0') &&
         appendUnit(data, BLOCK_CAPACITY, size, L'\0');
}

int runChild(const wchar_t* mode)
{
  auto executable = std::array<wchar_t, MAX_EXECUTABLE_LENGTH>{};
  const auto length =
      GetModuleFileNameW(nullptr, executable.data(), MAX_EXECUTABLE_LENGTH);
  if (length == 0 || length >= MAX_EXECUTABLE_LENGTH) {
    return CHILD_NOT_RUN;
  }
  auto command = std::array<wchar_t, COMMAND_CAPACITY>{};
  auto commandSize = std::size_t{0};
  wchar_t* const commandData = command.data();
  if (!append(commandData, COMMAND_CAPACITY, commandSize, L"\"") ||
      !append(commandData, COMMAND_CAPACITY, commandSize, executable.data()) ||
      !append(commandData, COMMAND_CAPACITY, commandSize, L"\" ") ||
      !append(commandData, COMMAND_CAPACITY, commandSize, mode)) {
    return CHILD_NOT_RUN;
  }
  auto environment = std::array<wchar_t, BLOCK_CAPACITY>{};
  if (!loneSurrogateEnvironment(environment)) {
    return CHILD_NOT_RUN;
  }
  auto startup = STARTUPINFOW{};
  startup.cb = sizeof(startup);
  auto process = PROCESS_INFORMATION{};
  if (CreateProcessW(nullptr, commandData, nullptr, nullptr, 0,
                     CREATE_UNICODE_ENVIRONMENT, environment.data(), nullptr,
                     &startup, &process) == 0) {
    return CHILD_NOT_RUN;
  }
  const auto waited = WaitForSingleObject(process.hProcess, CHILD_TIMEOUT_MS);
  auto code = DWORD{};
  const auto exited = waited == WAIT_OBJECT_0 &&
                      GetExitCodeProcess(process.hProcess, &code) != 0;
  if (!exited) {
    static_cast<void>(TerminateProcess(process.hProcess, 1));
  }
  static_cast<void>(CloseHandle(process.hThread));
  static_cast<void>(CloseHandle(process.hProcess));
  return exited ? static_cast<int>(code) : CHILD_TIMED_OUT;
}

int loadCode()
{
  const auto data = nacar::tz_detail::loadZoneData(ZONE_NAME);
  if (data) {
    return CHILD_SUCCEEDED;
  }
  return nacar::is(data.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME)
             ? CHILD_MATCHED
             : CHILD_OTHER_ERROR;
}

int systemCode()
{
  const auto zone = nacar::findSystemTimeZone();
  if (zone) {
    return CHILD_SUCCEEDED;
  }
  return nacar::is(zone.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME)
             ? CHILD_MATCHED
             : CHILD_OTHER_ERROR;
}

int runProbe(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "control") {
    return 0;
  }
  if (scenario == "surrogate-load-child") {
    return loadCode();
  }
  if (scenario == "surrogate-system-child") {
    return systemCode();
  }
  if (scenario == "surrogate-load") {
    if (runChild(L"surrogate-load-child") != CHILD_MATCHED) {
      return 1;
    }
    report(LOAD_LINE);
    return 0;
  }
  if (scenario == "surrogate-system") {
    if (runChild(L"surrogate-system-child") != CHILD_MATCHED) {
      return 1;
    }
    report(SYSTEM_LINE);
    return 0;
  }
  return 2;
}
}

int main(int argc, char* const* argv)
{
  return runProbe(argc, argv);
}
