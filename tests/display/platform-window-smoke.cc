#include "platform/events.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_stdinc.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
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
using nacar::platform::WindowShown;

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

bool isShownOf(const Event& event, WindowId id)
{
  const auto* shown = std::get_if<WindowShown>(&event);
  return shown != nullptr && shown->window == id;
}

bool pumpUntilShown(nacar::platform::Platform& platform, WindowId id)
{
  const auto deadline = std::chrono::steady_clock::now() + SHOW_TIMEOUT;
  auto events = std::vector<Event>{};
  while (std::chrono::steady_clock::now() < deadline) {
    events.clear();
    if (!platform.waitEvents(events, PUMP_SLICE).has_value()) {
      return false;
    }
    for (const auto& event : events) {
      if (isShownOf(event, id)) {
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

void reportFailure(const char* message)
{
  static_cast<void>(std::fputs(message, stderr));
}
}

int main()
{
  if (!isEnabled()) {
    return SKIP_CODE;
  }
  auto started = Platform::start(PlatformDesc{});
  if (!started.has_value()) {
    reportFailure("display smoke: start failed\n");
    return FAILURE_CODE;
  }
  auto& platform = *started;
  const auto created =
      platform.createWindow(WindowDesc{.title = "nacar display smoke",
                                       .width = WINDOW_EDGE,
                                       .height = WINDOW_EDGE,
                                       .resizable = false});
  if (!created.has_value()) {
    reportFailure("display smoke: createWindow failed\n");
    return FAILURE_CODE;
  }
  const auto id = *created;
  if (!pumpUntilShown(platform, id)) {
    reportFailure("display smoke: no shown event for the window before the "
                  "deadline\n");
    return FAILURE_CODE;
  }
  const auto metrics = platform.windowMetrics(id);
  if (!metrics.has_value()) {
    reportFailure("display smoke: windowMetrics failed\n");
    return FAILURE_CODE;
  }
  if (!sizeIsRight(*metrics)) {
    reportFailure(
        "display smoke: window is not 320 by 320 points at its pixel scale\n");
    return FAILURE_CODE;
  }
  if (!platform.destroyWindow(id).has_value()) {
    reportFailure("display smoke: destroyWindow failed\n");
    return FAILURE_CODE;
  }
  return 0;
}
