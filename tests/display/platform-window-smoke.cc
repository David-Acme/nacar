#include "platform/events.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_stdinc.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fmt/base.h>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <variant>
#include <vector>

namespace
{
using nacar::platform::Event;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
using nacar::platform::WindowMetrics;

constexpr auto SKIP_CODE = 77;
constexpr auto FAILURE_CODE = 1;
constexpr auto WINDOW_EDGE = 320.0;
constexpr auto SHOW_TIMEOUT = std::chrono::seconds{5};
constexpr auto PUMP_SLICE = std::chrono::milliseconds{50};

bool isEnabled()
{
  const auto* value = SDL_getenv("NACAR_DISPLAY_TESTS");
  return value != nullptr && std::string_view{value} == "1";
}

bool isWindowEvent(const Event& event, WindowId id)
{
  if (const auto* resized =
          std::get_if<nacar::platform::WindowResized>(&event)) {
    return resized->window == id;
  }
  if (const auto* scaled =
          std::get_if<nacar::platform::WindowScaleChanged>(&event)) {
    return scaled->window == id;
  }
  return false;
}

bool pumpUntilWindowEvent(nacar::platform::Platform& platform, WindowId id)
{
  const auto deadline = std::chrono::steady_clock::now() + SHOW_TIMEOUT;
  auto events = std::vector<Event>{};
  while (std::chrono::steady_clock::now() < deadline) {
    events.clear();
    if (!platform.waitEvents(events, PUMP_SLICE).has_value()) {
      return false;
    }
    for (const auto& event : events) {
      if (isWindowEvent(event, id)) {
        return true;
      }
    }
  }
  return false;
}

bool sizeIsRight(const WindowMetrics& metrics)
{
  const auto pixelEdge = static_cast<std::int32_t>(
      std::lround(WINDOW_EDGE * static_cast<double>(metrics.displayScale)));
  return metrics.width == static_cast<std::int32_t>(WINDOW_EDGE) &&
         metrics.height == static_cast<std::int32_t>(WINDOW_EDGE) &&
         metrics.pixelWidth == pixelEdge && metrics.pixelHeight == pixelEdge;
}
}

int main()
{
  if (!isEnabled()) {
    return SKIP_CODE;
  }
  auto started = Platform::start(PlatformDesc{});
  if (!started.has_value()) {
    fmt::print(stderr, "display smoke: start failed\n");
    return FAILURE_CODE;
  }
  auto& platform = *started;
  const auto created =
      platform.createWindow(WindowDesc{.title = "nacar display smoke",
                                       .width = WINDOW_EDGE,
                                       .height = WINDOW_EDGE,
                                       .resizable = false});
  if (!created.has_value()) {
    fmt::print(stderr, "display smoke: createWindow failed\n");
    return FAILURE_CODE;
  }
  const auto id = *created;
  static_cast<void>(pumpUntilWindowEvent(platform, id));
  const auto metrics = platform.windowMetrics(id);
  if (!metrics.has_value()) {
    fmt::print(stderr, "display smoke: windowMetrics failed\n");
    return FAILURE_CODE;
  }
  if (!sizeIsRight(*metrics)) {
    fmt::print(
        stderr,
        "display smoke: window is not 320 by 320 points at its pixel scale\n");
    return FAILURE_CODE;
  }
  if (!platform.destroyWindow(id).has_value()) {
    fmt::print(stderr, "display smoke: destroyWindow failed\n");
    return FAILURE_CODE;
  }
  return 0;
}
