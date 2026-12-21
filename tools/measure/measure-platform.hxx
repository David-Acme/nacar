#pragma once

#include "measure/measure-counters.hxx"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::measure
{
inline constexpr auto REPORT_VARIABLE = std::string_view{"NACAR_MEASURE_FD"};
inline constexpr auto QUIT_VARIABLE = std::string_view{"NACAR_MEASURE_QUIT"};

struct ChildRequest
{
  std::filesystem::path program;
  std::vector<std::string> arguments;
};

struct ChildHandles
{
  std::uintptr_t process = 0;
  std::uintptr_t report = 0;
  std::uintptr_t quit = 0;
};

struct ExitInfo
{
  bool exitedNormally = false;
  std::uint64_t code = 0;
  std::optional<std::uint64_t> peakRssBytes;
};

Result<ChildHandles> startChild(const ChildRequest& request);
Result<std::size_t> readReport(const ChildHandles& child, char* buffer,
                               std::size_t size);
Result<void> requestQuit(const ChildHandles& child);
Result<void> forceStop(const ChildHandles& child);
Result<ExitInfo> waitForExit(const ChildHandles& child);
Result<std::optional<std::uint64_t>>
livePeakRssBytes(const ChildHandles& child);
Result<void> closeChild(const ChildHandles& child);
bool wakeupsSupported();
bool wakeupsExact();
Result<WakeupSample> wakeupSample(const ChildHandles& child);
}
