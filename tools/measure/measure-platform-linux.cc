#include "measure/measure-counters.hxx"
#include "measure/measure-errors.hxx"
#include "measure/measure-platform.hxx"
#include "measure/measure-posix.hxx"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <system_error>
#include <tl/expected.hpp>
#include <unistd.h>

namespace nacar::measure
{
namespace
{
constexpr auto BYTES_PER_KIB = std::uint64_t{1024};
constexpr auto PROC_ROOT = std::string_view{"/proc"};
constexpr auto TASK_DIRECTORY = std::string_view{"task"};
constexpr auto STATUS_FILE = std::string_view{"status"};
constexpr auto DECIMAL_BASE = 10;

Result<std::string> readText(const std::filesystem::path& file)
{
  const auto stream = std::ifstream{file};
  if (!stream) {
    return fail(measure_errors::COUNTER_FAILED, "cannot open " + file.string());
  }
  auto text = std::ostringstream{};
  text << stream.rdbuf();
  return text.str();
}

bool isDecimal(const std::string& text)
{
  return !text.empty() &&
         text.find_first_not_of("0123456789") == std::string::npos;
}

std::optional<std::uint64_t> parseHighWaterKiB(std::string_view status)
{
  constexpr auto KEY = std::string_view{"VmHWM:"};
  constexpr auto UNIT = std::string_view{" kB"};
  const auto start = status.find(KEY);
  if (start == std::string_view::npos) {
    return std::nullopt;
  }
  auto rest = status.substr(start + KEY.size());
  while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) {
    rest.remove_prefix(1);
  }
  auto value = std::uint64_t{0};
  const auto* last = rest.data() + rest.size();
  const auto parsed = std::from_chars(rest.data(), last, value, DECIMAL_BASE);
  if (parsed.ec != std::errc{} || parsed.ptr == rest.data()) {
    return std::nullopt;
  }
  const auto unit =
      std::string_view{parsed.ptr, static_cast<std::size_t>(last - parsed.ptr)};
  if (!unit.starts_with(UNIT)) {
    return std::nullopt;
  }
  return value;
}
}

bool wakeupsSupported()
{
  return true;
}

bool wakeupsExact()
{
  return true;
}

char** inheritedEnvironment()
{
  return environ;
}

Result<ExitInfo> waitForExit(const ChildHandles& child)
{
  return reapChild(child);
}

Result<std::optional<std::uint64_t>> livePeakRssBytes(const ChildHandles& child)
{
  const auto pid = static_cast<pid_t>(child.process);
  const auto file =
      std::filesystem::path{PROC_ROOT} / std::to_string(pid) / "status";
  const auto status = readText(file);
  if (!status) {
    return tl::unexpected<Error>{status.error()};
  }
  const auto kib = parseHighWaterKiB(*status);
  if (!kib) {
    return fail(measure_errors::COUNTER_FAILED,
                "VmHWM is not readable in " + file.string());
  }
  if (*kib == 0) {
    return fail(measure_errors::COUNTER_FAILED,
                "VmHWM is zero while the program runs");
  }
  return std::optional<std::uint64_t>{*kib * BYTES_PER_KIB};
}

Result<WakeupSample> wakeupSample(const ChildHandles& child)
{
  const auto pid = static_cast<pid_t>(child.process);
  const auto tasks = std::filesystem::path{PROC_ROOT} / std::to_string(pid) /
                     std::string{TASK_DIRECTORY};
  auto error = std::error_code{};
  auto entries = std::filesystem::directory_iterator{tasks, error};
  if (error) {
    return fail(measure_errors::COUNTER_FAILED,
                "cannot list " + tasks.string());
  }
  auto sample = WakeupSample{};
  for (; entries != std::filesystem::directory_iterator{};
       entries.increment(error)) {
    if (error) {
      return fail(measure_errors::COUNTER_FAILED,
                  "cannot read " + tasks.string());
    }
    const auto& entry = *entries;
    const auto name = entry.path().filename().string();
    if (!isDecimal(name)) {
      continue;
    }
    const auto status = readText(entry.path() / std::string{STATUS_FILE});
    if (!status) {
      if (std::filesystem::exists(entry.path(), error)) {
        return tl::unexpected<Error>{status.error()};
      }
      continue;
    }
    const auto count = parseSwitchCount(*status);
    if (!count) {
      return tl::unexpected<Error>{count.error()};
    }
    sample[std::stoull(name, nullptr, DECIMAL_BASE)] = *count;
  }
  return sample;
}
}
