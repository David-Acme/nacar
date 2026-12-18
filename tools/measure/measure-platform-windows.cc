#include "measure/measure-counters.hxx"
#include "measure/measure-errors.hxx"
#include "measure/measure-platform.hxx"

#include <windows.h>

#include <array>
#include <basetsd.h>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <errhandlingapi.h>
#include <fileapi.h>
#include <handleapi.h>
#include <heapapi.h>
#include <limits>
#include <memory>
#include <minwinbase.h>
#include <minwindef.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <namedpipeapi.h>
#include <optional>
#include <processenv.h>
#include <processthreadsapi.h>
#include <psapi.h>
#include <realtimeapiset.h>
#include <string>
#include <string_view>
#include <stringapiset.h>
#include <synchapi.h>
#include <tl/expected.hpp>
#include <vector>
#include <winerror.h>
#include <winnls.h>
#include <winnt.h>

namespace nacar::measure
{
namespace
{
constexpr auto WAIT_FOREVER = std::numeric_limits<DWORD>::max();
constexpr auto READ_CHUNK_LIMIT = std::size_t{1U << 20U};
constexpr auto NUL = L'\0';
constexpr auto SPACE = L' ';
constexpr auto QUOTE = L'"';
constexpr auto BACKSLASH = L'\\';
constexpr auto ASSIGNMENT = L'=';
constexpr auto WAKEUP_KEY = std::uint64_t{0};
constexpr auto SELF_CHECK_ITERATIONS = std::uint64_t{1000000U};

HANDLE toHandle(std::uintptr_t value)
{
  return std::bit_cast<HANDLE>(value);
}

std::uintptr_t toValue(HANDLE handle)
{
  return std::bit_cast<std::uintptr_t>(handle);
}

std::wstring toWide(std::string_view text)
{
  if (text.empty()) {
    return {};
  }
  const auto size =
      MultiByteToWideChar(CP_UTF8, 0, text.data(),
                          static_cast<int>(text.size()), nullptr, 0);
  auto wide = std::wstring(static_cast<std::size_t>(size), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                      wide.data(), size);
  return wide;
}

std::wstring quoteArgument(const std::wstring& argument)
{
  if (!argument.empty() &&
      argument.find_first_of(L" \t\"") == std::wstring::npos) {
    return argument;
  }
  auto quoted = std::wstring{1, QUOTE};
  auto backslashes = std::size_t{0};
  for (const auto character : argument) {
    if (character == BACKSLASH) {
      backslashes += 1U;
      continue;
    }
    if (character == QUOTE) {
      quoted.append(backslashes * 2U + 1U, BACKSLASH);
    }
    else {
      quoted.append(backslashes, BACKSLASH);
    }
    backslashes = 0;
    quoted.push_back(character);
  }
  quoted.append(backslashes * 2U, BACKSLASH);
  quoted.push_back(QUOTE);
  return quoted;
}

std::wstring environmentWithHandles(HANDLE report, HANDLE quit)
{
  auto environment = std::wstring{};
  auto* block = GetEnvironmentStringsW();
  for (const auto* entry = block; *entry != NUL;
       entry += std::wstring_view{entry}.size() + 1U) {
    environment.append(entry, std::wstring_view{entry}.size() + 1U);
  }
  FreeEnvironmentStringsW(block);
  environment += toWide(REPORT_VARIABLE);
  environment.push_back(ASSIGNMENT);
  environment += std::to_wstring(toValue(report));
  environment.push_back(NUL);
  environment += toWide(QUIT_VARIABLE);
  environment.push_back(ASSIGNMENT);
  environment += std::to_wstring(toValue(quit));
  environment.push_back(NUL);
  environment.push_back(NUL);
  return environment;
}

std::string lastError()
{
  return "error " + std::to_string(GetLastError());
}

Result<std::uint64_t> cycleTimeOf(HANDLE process)
{
  auto cycles = ULONG64{0};
  if (QueryProcessCycleTime(process, &cycles) == 0) {
    return fail(measure_errors::COUNTER_FAILED,
                "QueryProcessCycleTime failed, " + lastError());
  }
  return static_cast<std::uint64_t>(cycles);
}

void closeIfOpen(HANDLE handle)
{
  if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
    CloseHandle(handle);
  }
}

void freeAttributeList(void* list)
{
  static_cast<void>(HeapFree(GetProcessHeap(), 0, list));
}

using AttributeListBuffer = std::unique_ptr<void, decltype(&freeAttributeList)>;
}

bool wakeupsExact()
{
  return false;
}

bool wakeupsSupported()
{
  const auto before = cycleTimeOf(GetCurrentProcess());
  volatile auto sink = std::uint64_t{0};
  for (auto i = std::uint64_t{0}; i < SELF_CHECK_ITERATIONS; ++i) {
    sink = sink + i;
  }
  const auto after = cycleTimeOf(GetCurrentProcess());
  return before && after && *after > *before;
}

Result<ChildHandles> startChild(const ChildRequest& request)
{
  auto security = SECURITY_ATTRIBUTES{.nLength = sizeof(SECURITY_ATTRIBUTES),
                                      .lpSecurityDescriptor = nullptr,
                                      .bInheritHandle = true};
  auto readPipe = HANDLE{nullptr};
  auto writePipe = HANDLE{nullptr};
  if (CreatePipe(&readPipe, &writePipe, &security, 0) == 0) {
    return fail(measure_errors::SPAWN_FAILED,
                "CreatePipe failed, " + lastError());
  }
  SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
  const auto quit = CreateEventW(&security, true, false, nullptr);
  const auto nul =
      CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                  &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  auto output = HANDLE{nullptr};
  const auto duplicated =
      DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE),
                      GetCurrentProcess(), &output, 0, true,
                      DUPLICATE_SAME_ACCESS);
  if (quit == nullptr || nul == INVALID_HANDLE_VALUE || duplicated == 0) {
    const auto error = lastError();
    closeIfOpen(readPipe);
    closeIfOpen(writePipe);
    closeIfOpen(quit);
    closeIfOpen(nul);
    closeIfOpen(output);
    return fail(measure_errors::SPAWN_FAILED,
                "cannot create the handles of the child, " + error);
  }

  auto listSize = SIZE_T{0};
  InitializeProcThreadAttributeList(nullptr, 1, 0, &listSize);
  const auto listBuffer =
      AttributeListBuffer{HeapAlloc(GetProcessHeap(), 0, listSize),
                          &freeAttributeList};
  auto* attributes =
      static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(listBuffer.get());
  if (InitializeProcThreadAttributeList(attributes, 1, 0, &listSize) == 0) {
    return fail(measure_errors::SPAWN_FAILED,
                "InitializeProcThreadAttributeList failed, " + lastError());
  }
  auto inherited = std::array<HANDLE, 4>{writePipe, quit, nul, output};
  if (UpdateProcThreadAttribute(attributes, 0,
                                PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                static_cast<LPVOID>(inherited.data()),
                                inherited.size() * sizeof(HANDLE), nullptr,
                                nullptr) == 0) {
    const auto error = lastError();
    DeleteProcThreadAttributeList(attributes);
    return fail(measure_errors::SPAWN_FAILED,
                "UpdateProcThreadAttribute failed, " + error);
  }

  auto startup = STARTUPINFOEXW{};
  startup.StartupInfo.cb = sizeof(STARTUPINFOEXW);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = nul;
  startup.StartupInfo.hStdOutput = output;
  startup.StartupInfo.hStdError = output;
  startup.lpAttributeList = attributes;

  auto command = quoteArgument(request.program.wstring());
  for (const auto& argument : request.arguments) {
    command.push_back(SPACE);
    command += quoteArgument(toWide(argument));
  }
  auto commandBuffer = std::vector<wchar_t>(command.begin(), command.end());
  commandBuffer.push_back(NUL);
  auto environment = environmentWithHandles(writePipe, quit);
  auto process = PROCESS_INFORMATION{};
  const auto created =
      CreateProcessW(request.program.wstring().c_str(), commandBuffer.data(),
                     nullptr, nullptr, true,
                     EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT,
                     environment.data(), nullptr, &startup.StartupInfo,
                     &process);
  DeleteProcThreadAttributeList(attributes);
  closeIfOpen(nul);
  closeIfOpen(output);
  closeIfOpen(writePipe);
  if (created == 0) {
    closeIfOpen(readPipe);
    closeIfOpen(quit);
    return fail(measure_errors::SPAWN_FAILED, "CreateProcessW failed for " +
                                                  request.program.string() +
                                                  ", " + lastError());
  }
  CloseHandle(process.hThread);
  return ChildHandles{.process = toValue(process.hProcess),
                      .report = toValue(readPipe),
                      .quit = toValue(quit)};
}

Result<std::size_t> readReport(const ChildHandles& child, char* buffer,
                               std::size_t size)
{
  const auto chunk =
      static_cast<DWORD>(size < READ_CHUNK_LIMIT ? size : READ_CHUNK_LIMIT);
  auto read = DWORD{0};
  if (ReadFile(toHandle(child.report), buffer, chunk, &read, nullptr) == 0) {
    if (GetLastError() == ERROR_BROKEN_PIPE) {
      return std::size_t{0};
    }
    return fail(measure_errors::REPORT_READ_FAILED,
                "ReadFile failed, " + lastError());
  }
  return static_cast<std::size_t>(read);
}

Result<void> requestQuit(const ChildHandles& child)
{
  if (SetEvent(toHandle(child.quit)) == 0) {
    return fail(measure_errors::SIGNAL_FAILED,
                "SetEvent failed, " + lastError());
  }
  return {};
}

Result<void> forceStop(const ChildHandles& child)
{
  if (TerminateProcess(toHandle(child.process), 1) == 0) {
    return fail(measure_errors::SIGNAL_FAILED,
                "TerminateProcess failed, " + lastError());
  }
  return {};
}

Result<ExitInfo> waitForExit(const ChildHandles& child)
{
  const auto process = toHandle(child.process);
  if (WaitForSingleObject(process, WAIT_FOREVER) != WAIT_OBJECT_0) {
    return fail(measure_errors::EXIT_WAIT_FAILED,
                "WaitForSingleObject failed, " + lastError());
  }
  auto code = DWORD{0};
  if (GetExitCodeProcess(process, &code) == 0) {
    return fail(measure_errors::EXIT_WAIT_FAILED,
                "GetExitCodeProcess failed, " + lastError());
  }
  return ExitInfo{.exitedNormally = true,
                  .code = static_cast<std::uint64_t>(code),
                  .peakRssBytes = std::nullopt};
}

Result<std::optional<std::uint64_t>> livePeakRssBytes(const ChildHandles& child)
{
  const auto process = toHandle(child.process);
  auto counters = PROCESS_MEMORY_COUNTERS{};
  counters.cb = sizeof(PROCESS_MEMORY_COUNTERS);
  if (GetProcessMemoryInfo(process, &counters, sizeof(counters)) == 0) {
    return fail(measure_errors::COUNTER_FAILED,
                "GetProcessMemoryInfo failed, " + lastError());
  }
  if (counters.PeakWorkingSetSize == 0) {
    return fail(measure_errors::COUNTER_FAILED,
                "PeakWorkingSetSize is zero while the program runs");
  }
  return std::optional<std::uint64_t>{
      static_cast<std::uint64_t>(counters.PeakWorkingSetSize)};
}

Result<void> closeChild(const ChildHandles& child)
{
  closeIfOpen(toHandle(child.report));
  closeIfOpen(toHandle(child.quit));
  closeIfOpen(toHandle(child.process));
  return {};
}

Result<WakeupSample> wakeupSample(const ChildHandles& child)
{
  const auto cycles = cycleTimeOf(toHandle(child.process));
  if (!cycles) {
    return tl::unexpected<Error>{cycles.error()};
  }
  return WakeupSample{{WAKEUP_KEY, *cycles}};
}
}
