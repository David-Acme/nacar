#include "app/frame-loop.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"
#include "scene/scene.hxx"

#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <string_view>
#include <utility>

namespace
{
using nacar::app::FrameLoop;
using nacar::app::FrameLoopDesc;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;

constexpr auto SKIP_CODE = 77;
constexpr auto FAILURE_CODE = 1;
constexpr auto WINDOW_EDGE = 160.0;
constexpr auto PRESENT_TIMEOUT = std::chrono::seconds{5};
constexpr auto PUMP_SLICE = std::chrono::milliseconds{50};
constexpr auto GREEN = Color{.red = 30, .green = 220, .blue = 40, .alpha = 255};
constexpr auto BLUE = Color{.red = 30, .green = 40, .blue = 220, .alpha = 255};

bool isEnabled()
{
  const auto* value = SDL_getenv("NACAR_DISPLAY_TESTS");
  return value != nullptr && std::string_view{value} == "1";
}

void reportFailure(const char* message)
{
  static_cast<void>(std::fputs(message, stderr));
}

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

NodeHandle addFullRect(Scene& scene, Color fill)
{
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(0.0F);
  style.inset.top = points(0.0F);
  style.width = points(static_cast<float>(WINDOW_EDGE));
  style.height = points(static_cast<float>(WINDOW_EDGE));
  auto node = scene.createNode(NodeKind::rect);
  if (!node.has_value() || !scene.setStyle(*node, style).has_value() ||
      !scene.appendChild(scene.root(), *node).has_value() ||
      !scene.setFill(*node, fill).has_value()) {
    return NodeHandle{};
  }
  return *node;
}

template <typename Done>
bool pumpUntil(FrameLoop& loop, Done done)
{
  const auto deadline = std::chrono::steady_clock::now() + PRESENT_TIMEOUT;
  while (!done()) {
    if (std::chrono::steady_clock::now() >= deadline) {
      return false;
    }
    if (!loop.pumpFor(PUMP_SLICE).has_value()) {
      return false;
    }
  }
  return true;
}

bool centreIs(Color expected)
{
  auto count = 0;
  auto* windows = SDL_GetWindows(&count);
  if (windows == nullptr || count != 1) {
    return false;
  }
  auto* surface = SDL_GetWindowSurface(windows[0]);
  SDL_free(static_cast<void*>(windows));
  if (surface == nullptr) {
    return false;
  }
  auto red = std::uint8_t{0};
  auto green = std::uint8_t{0};
  auto blue = std::uint8_t{0};
  auto alpha = std::uint8_t{0};
  const auto x = surface->w / 2;
  const auto y = surface->h / 2;
  if (!SDL_ReadSurfacePixel(surface, x, y, &red, &green, &blue, &alpha)) {
    return false;
  }
  return red == expected.red && green == expected.green &&
         blue == expected.blue;
}
}

int main()
{
  if (!isEnabled()) {
    return SKIP_CODE;
  }
  auto started = Platform::start(PlatformDesc{});
  if (!started.has_value()) {
    reportFailure("app loop window: start failed\n");
    return FAILURE_CODE;
  }
  auto& platform = *started;
  const auto* driver = SDL_GetCurrentVideoDriver();
  if (driver == nullptr || std::string_view{driver} != "x11") {
    reportFailure("app loop window: the video driver is not x11\n");
    return FAILURE_CODE;
  }
  const auto created =
      platform.createWindow(WindowDesc{.title = "nacar app loop window",
                                       .width = WINDOW_EDGE,
                                       .height = WINDOW_EDGE,
                                       .resizable = false});
  if (!created.has_value()) {
    reportFailure("app loop window: createWindow failed\n");
    return FAILURE_CODE;
  }
  const auto id = *created;
  auto scenes = Scene::create();
  if (!scenes.has_value()) {
    reportFailure("app loop window: Scene::create failed\n");
    return FAILURE_CODE;
  }
  auto scene = std::move(*scenes);
  const auto node = addFullRect(scene, GREEN);
  auto loop = FrameLoop::create(FrameLoopDesc{
      .platform = platform,
      .window = id,
      .scene = scene,
      .beforeRaster = {},
  });
  if (!loop.has_value()) {
    reportFailure("app loop window: FrameLoop::create failed\n");
    return FAILURE_CODE;
  }
  if (!pumpUntil(**loop, [] { return centreIs(GREEN); })) {
    reportFailure(
        "app loop window: the first frame did not reach the window\n");
    return FAILURE_CODE;
  }
  if (!scene.setFill(node, BLUE).has_value() ||
      !pumpUntil(**loop, [] { return centreIs(BLUE); })) {
    reportFailure(
        "app loop window: the second frame did not reach the window\n");
    return FAILURE_CODE;
  }
  loop->reset();
  if (!platform.destroyWindow(id).has_value()) {
    reportFailure("app loop window: destroyWindow failed\n");
    return FAILURE_CODE;
  }
  return 0;
}
