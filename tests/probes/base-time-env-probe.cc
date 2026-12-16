#include "base/time/tz-source.hxx"

#include <windows.h>

#include <cstdio>
#include <handleapi.h>
#include <libloaderapi.h>
#include <minwindef.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <processenv.h>
#include <processthreadsapi.h>
#include <string>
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
constexpr DWORD MAX_EXECUTABLE_LENGTH = 32768;
constexpr DWORD CHILD_TIMEOUT_MS = 60000;
constexpr int CHILD_MATCHED = 0;
constexpr int CHILD_SUCCEEDED = 1;
constexpr int CHILD_OTHER_ERROR = 2;
constexpr int CHILD_NOT_RUN = -1;
constexpr int CHILD_TIMED_OUT = -2;
constexpr int PROBE_THREW = 3;

void report(std::string_view line)
{
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stdout));
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stderr));
}

std::wstring systemRootValue()
{
  auto value = std::wstring(MAX_PATH, L'\0');
  const auto length =
      GetEnvironmentVariableW(L"SystemRoot", value.data(), MAX_PATH);
  if (length == 0 || length >= MAX_PATH) {
    return L"C:\\Windows";
  }
  value.resize(length);
  return value;
}

std::wstring loneSurrogateEnvironment()
{
  auto block = std::wstring{L"TZ="};
  block.push_back(LONE_SURROGATE);
  block.push_back(L'\0');
  block += L"SystemRoot=" + systemRootValue();
  block.push_back(L'\0');
  block.push_back(L'\0');
  return block;
}

int runChild(const wchar_t* mode)
{
  auto executable = std::wstring(MAX_EXECUTABLE_LENGTH, L'\0');
  const auto length =
      GetModuleFileNameW(nullptr, executable.data(), MAX_EXECUTABLE_LENGTH);
  if (length == 0 || length >= MAX_EXECUTABLE_LENGTH) {
    return CHILD_NOT_RUN;
  }
  executable.resize(length);
  auto command = L"\"" + executable + L"\" " + mode;
  auto environment = loneSurrogateEnvironment();
  auto startup = STARTUPINFOW{};
  startup.cb = sizeof(startup);
  auto process = PROCESS_INFORMATION{};
  if (CreateProcessW(nullptr, command.data(), nullptr, nullptr, 0,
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
}

namespace
{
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
  try {
    return runProbe(argc, argv);
  }
  catch (...) {
    return PROBE_THREW;
  }
}
