#include "measure-probe-platform.hxx"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <poll.h>
#include <string_view>
#include <unistd.h>

namespace nacar::measure_probe
{
namespace
{
constexpr auto REPORT_VARIABLE = "NACAR_MEASURE_FD";
constexpr auto DECIMAL_BASE = 10;

std::atomic<bool>& quitRequested()
{
  static std::atomic<bool> requested{false};
  return requested;
}

void onTerminate(int)
{
  quitRequested().store(true);
}

std::optional<int> reportDescriptor()
{
  const auto* value = std::getenv(REPORT_VARIABLE);
  if (value == nullptr) {
    return std::nullopt;
  }
  return static_cast<int>(std::strtol(value, nullptr, DECIMAL_BASE));
}
}

bool reportAvailable()
{
  return reportDescriptor().has_value();
}

bool writeRecord(std::string_view line)
{
  const auto descriptor = reportDescriptor();
  if (!descriptor) {
    return false;
  }
  auto written = std::size_t{0};
  while (written < line.size()) {
    const auto count =
        write(*descriptor, line.data() + written, line.size() - written);
    if (count < 0) {
      return false;
    }
    written += static_cast<std::size_t>(count);
  }
  return true;
}

void installQuitRequest()
{
  static_cast<void>(std::signal(SIGTERM, onTerminate));
}

void ignoreQuitRequest()
{
  static_cast<void>(std::signal(SIGTERM, SIG_IGN));
}

bool waitForQuitRequest(std::optional<std::chrono::milliseconds> timeout)
{
  const auto deadline = std::chrono::steady_clock::now() +
                        timeout.value_or(std::chrono::milliseconds{0});
  while (!quitRequested().load()) {
    auto wait = -1;
    if (timeout) {
      const auto remaining = deadline - std::chrono::steady_clock::now();
      if (remaining <= std::chrono::milliseconds{0}) {
        return false;
      }
      wait = static_cast<int>(
          std::chrono::ceil<std::chrono::milliseconds>(remaining).count());
    }
    poll(nullptr, 0, wait);
  }
  return true;
}
}
