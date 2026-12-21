#include "app/frame-loop.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "platform/events.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"
#include "render-canvas.hxx"
#include "render/render-errors.hxx"
#include "scene/scene.hxx"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <semaphore>
#include <utility>
#include <variant>
#include <vector>

namespace
{
namespace support = nacar::render_test;
using nacar::app::FrameLoop;
using nacar::app::FrameLoopDesc;
using nacar::platform::Event;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WakeRequested;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using Clock = std::chrono::steady_clock;

constexpr auto PRESENT_DEADLINE = std::chrono::seconds{10};
constexpr auto IDLE_WINDOW = std::chrono::milliseconds{300};
constexpr auto WAIT_LIMIT = std::chrono::seconds{10};
constexpr auto LONG_IDLE_WINDOW = std::chrono::milliseconds{1500};
constexpr auto WATCHDOG = std::chrono::seconds{5};
constexpr auto LOST_WAKE_LIMIT = std::chrono::seconds{3};

Platform startOffscreen()
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE(started.has_value());
  return std::move(started.value());
}

WindowId openHidden(Platform& platform)
{
  auto id = platform.createWindow(WindowDesc{.title = "frame loop",
                                             .width = 32.0,
                                             .height = 24.0,
                                             .resizable = true,
                                             .hidden = true});
  REQUIRE(id.has_value());
  return *id;
}

SDL_Window* onlyWindow()
{
  auto count = 0;
  auto* windows = SDL_GetWindows(&count);
  REQUIRE(windows != nullptr);
  REQUIRE(count == 1);
  auto* window = windows[0];
  SDL_free(static_cast<void*>(windows));
  return window;
}

SDL_Surface* surfaceOfOnlyWindow()
{
  auto* surface = SDL_GetWindowSurface(onlyWindow());
  REQUIRE(surface != nullptr);
  return surface;
}

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

struct RectDesc
{
  Scene& scene;
  nacar::Frame box;
  Color fill;
};

NodeHandle addRect(RectDesc desc)
{
  const auto& [scene, box, fill] = desc;
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(box.x);
  style.inset.top = points(box.y);
  style.width = points(box.width);
  style.height = points(box.height);
  auto node = scene.createNode(NodeKind::rect);
  REQUIRE(node.has_value());
  REQUIRE(scene.setStyle(*node, style).has_value());
  REQUIRE(scene.appendChild(scene.root(), *node).has_value());
  REQUIRE(scene.setFill(*node, fill).has_value());
  return *node;
}

std::unique_ptr<FrameLoop> createLoop(FrameLoopDesc desc)
{
  auto loop = FrameLoop::create(std::move(desc));
  REQUIRE(loop.has_value());
  return std::move(*loop);
}

void settle(FrameLoop& loop)
{
  const auto deadline = Clock::now() + PRESENT_DEADLINE;
  auto previous = loop.counters();
  for (;;) {
    REQUIRE(Clock::now() < deadline);
    REQUIRE(loop.pumpFor(std::chrono::milliseconds{20}).has_value());
    const auto current = loop.counters();
    if (!loop.frameInFlight() &&
        current.framesProduced == previous.framesProduced &&
        current.framesPresented == previous.framesPresented) {
      return;
    }
    previous = current;
  }
}

void pumpUntilPresented(FrameLoop& loop, std::uint64_t presented)
{
  const auto deadline = Clock::now() + PRESENT_DEADLINE;
  while (loop.counters().framesPresented < presented) {
    REQUIRE(Clock::now() < deadline);
    REQUIRE(loop.pumpFor(std::chrono::milliseconds{100}).has_value());
  }
}

struct GoldenDesc
{
  Scene& scene;
  std::uint32_t width;
  std::uint32_t height;
};

support::Canvas goldenFor(GoldenDesc desc)
{
  const auto& [scene, width, height] = desc;
  auto builder = nacar::frame::DisplayListBuilder{};
  const auto viewport = Viewport{.width = static_cast<float>(width),
                                 .height = static_cast<float>(height)};
  REQUIRE(builder.build(scene, viewport).has_value());
  auto canvas = support::makeCanvas(width, height);
  REQUIRE(nacar::frame::paintFull(builder.list(), support::targetOf(canvas))
              .has_value());
  return canvas;
}

struct PixelAt
{
  SDL_Surface* surface;
  std::uint32_t x;
  std::uint32_t y;
};

void expectPixelIs(PixelAt at, const support::Canvas& canvas)
{
  const auto& [surface, x, y] = at;
  auto red = std::uint8_t{0};
  auto green = std::uint8_t{0};
  auto blue = std::uint8_t{0};
  auto alpha = std::uint8_t{0};
  REQUIRE(SDL_ReadSurfacePixel(surface, static_cast<int>(x),
                               static_cast<int>(y), &red, &green, &blue,
                               &alpha));
  const auto expected =
      support::pixelAt(support::PixelAtSpec{.canvas = canvas, .x = x, .y = y});
  CHECK(red == expected[0]);
  CHECK(green == expected[1]);
  CHECK(blue == expected[2]);
}

void fillWithSentinel(SDL_Surface* surface)
{
  REQUIRE(SDL_FillSurfaceRect(surface, nullptr,
                              SDL_MapSurfaceRGB(surface, 9, 9, 9)));
}

void expectSentinel(PixelAt at)
{
  const auto& [surface, x, y] = at;
  auto red = std::uint8_t{0};
  auto green = std::uint8_t{0};
  auto blue = std::uint8_t{0};
  auto alpha = std::uint8_t{0};
  REQUIRE(SDL_ReadSurfacePixel(surface, static_cast<int>(x),
                               static_cast<int>(y), &red, &green, &blue,
                               &alpha));
  CHECK(red == 9);
  CHECK(green == 9);
  CHECK(blue == 9);
}
void openGate(std::atomic<bool>& gate)
{
  gate.store(true);
  gate.notify_all();
}

struct OpenOnExit
{
  explicit OpenOnExit(std::atomic<bool>& target) : gate{target} {}
  ~OpenOnExit() { openGate(gate); }
  OpenOnExit(const OpenOnExit&) = delete;
  OpenOnExit& operator=(const OpenOnExit&) = delete;
  OpenOnExit(OpenOnExit&&) = delete;
  OpenOnExit& operator=(OpenOnExit&&) = delete;

  std::atomic<bool>& gate;
};
}

TEST_CASE("frames present only the damage rect and match a CPU golden", "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  addRect({.scene = scene,
           .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
           .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  auto* surface = surfaceOfOnlyWindow();
  fillWithSentinel(surface);
  const auto base = loop->counters().framesPresented;

  addRect({.scene = scene,
           .box = nacar::Frame{.x = 4, .y = 3, .width = 6, .height = 5},
           .fill = Color{.red = 30, .green = 220, .blue = 40, .alpha = 255}});
  pumpUntilPresented(*loop, base + 1);

  const auto golden = goldenFor({.scene = scene, .width = 32, .height = 24});
  for (auto y = 0U; y < 24U; ++y) {
    for (auto x = 0U; x < 32U; ++x) {
      const auto inside = x >= 4U && x < 10U && y >= 3U && y < 8U;
      if (inside) {
        expectPixelIs({.surface = surface, .x = x, .y = y}, golden);
      }
      else {
        expectSentinel({.surface = surface, .x = x, .y = y});
      }
    }
  }
  CHECK(loop->counters().framesPresented == base + 1U);
}

TEST_CASE("a resize repaints the whole surface", "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  addRect({.scene = scene,
           .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
           .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto base = loop->counters().framesPresented;

  REQUIRE(SDL_SetWindowSize(onlyWindow(), 40, 30));
  pumpUntilPresented(*loop, base + 1);

  auto* surface = surfaceOfOnlyWindow();
  REQUIRE(surface->w == 40);
  REQUIRE(surface->h == 30);
  const auto golden = goldenFor({.scene = scene, .width = 40, .height = 30});
  for (auto y = 0U; y < 30U; ++y) {
    for (auto x = 0U; x < 40U; ++x) {
      expectPixelIs({.surface = surface, .x = x, .y = y}, golden);
    }
  }
}

TEST_CASE("idle for 300 ms gives no frames and no wakeups", "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  addRect({.scene = scene,
           .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
           .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto before = loop->counters();

  const auto begin = Clock::now();
  REQUIRE(loop->pumpFor(IDLE_WINDOW).has_value());
  const auto elapsed = Clock::now() - begin;

  CHECK(loop->counters() == before);
  CHECK(elapsed >= IDLE_WINDOW * 5 / 6);
}

TEST_CASE("a burst of changes while the render thread is busy coalesces",
          "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  const auto node = addRect(
      {.scene = scene,
       .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
       .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto entered = std::binary_semaphore{0};
  auto proceed = std::atomic<bool>{false};
  auto armed = std::atomic<bool>{false};
  auto loop = createLoop(
      {.platform = platform,
       .window = window,
       .scene = scene,
       .beforeRaster = [&entered, &proceed, &armed](std::vector<std::byte>&) {
         if (armed.exchange(false)) {
           entered.release();
           proceed.wait(false);
         }
       }});
  const auto openOnExit = OpenOnExit{proceed};
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto produced = loop->counters().framesProduced;
  const auto presented = loop->counters().framesPresented;

  armed.store(true);
  REQUIRE(scene
              .setFill(node,
                       Color{.red = 10, .green = 80, .blue = 90, .alpha = 255})
              .has_value());
  REQUIRE(loop->pumpFor(std::chrono::milliseconds{0}).has_value());
  REQUIRE(entered.try_acquire_for(WAIT_LIMIT));
  for (auto step = 1; step <= 10; ++step) {
    REQUIRE(
        scene
            .setFill(node, Color{.red = static_cast<std::uint8_t>(10 + step),
                                 .green = 80,
                                 .blue = 90,
                                 .alpha = 255})
            .has_value());
    REQUIRE(loop->pumpFor(std::chrono::milliseconds{0}).has_value());
    CHECK(loop->counters().framesProduced == produced + 1U);
    CHECK(loop->counters().framesPresented == presented);
  }
  openGate(proceed);

  pumpUntilPresented(*loop, presented + 1);
  pumpUntilPresented(*loop, presented + 2);
  CHECK(loop->counters().framesProduced == produced + 2U);
  CHECK(loop->counters().framesPresented == presented + 2U);
  const auto golden = goldenFor({.scene = scene, .width = 32, .height = 24});
  expectPixelIs({.surface = surfaceOfOnlyWindow(), .x = 0, .y = 0}, golden);
  expectPixelIs({.surface = surfaceOfOnlyWindow(), .x = 31, .y = 23}, golden);
}

TEST_CASE("destroying the loop joins a render thread with a frame in flight",
          "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  addRect({.scene = scene,
           .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
           .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto entered = std::binary_semaphore{0};
  auto proceed = std::atomic<bool>{false};
  auto loop = createLoop(
      {.platform = platform,
       .window = window,
       .scene = scene,
       .beforeRaster = [&entered, &proceed](std::vector<std::byte>&) {
         entered.release();
         proceed.wait(false);
       }});
  const auto openOnExit = OpenOnExit{proceed};
  REQUIRE(loop->pumpFor(std::chrono::milliseconds{0}).has_value());
  REQUIRE(entered.try_acquire_for(WAIT_LIMIT));
  REQUIRE(loop->counters().framesProduced == 1U);
  openGate(proceed);

  loop.reset();

  auto events = std::vector<nacar::platform::Event>{};
  REQUIRE(platform.pollEvents(events).has_value());
  REQUIRE(events.size() == 1U);
  CHECK(std::holds_alternative<nacar::platform::WakeRequested>(events[0]));
}

TEST_CASE("destroying an idle loop joins the render thread", "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});

  loop.reset();

  CHECK(loop == nullptr);
}

TEST_CASE("a quit request is reported by pump", "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});
  auto quit = SDL_Event{};
  quit.type = SDL_EVENT_QUIT;
  REQUIRE(SDL_PushEvent(&quit));

  const auto status = loop->pumpFor(std::chrono::milliseconds{0});

  REQUIRE(status.has_value());
  CHECK(status->quitRequested);
}

TEST_CASE("a finished frame wakes the UI thread without waiting for the "
          "completion check",
          "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  const auto node = addRect(
      {.scene = scene,
       .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
       .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto base = loop->counters().framesPresented;

  REQUIRE(scene
              .setFill(node,
                       Color{.red = 10, .green = 80, .blue = 90, .alpha = 255})
              .has_value());
  const auto wakeups = loop->counters().loopWakeups;
  REQUIRE(loop->pumpFor(std::chrono::seconds{2}).has_value());

  CHECK(loop->counters().framesPresented == base + 1U);
  CHECK(loop->counters().loopWakeups == wakeups + 1U);
}

TEST_CASE("idle for 1500 ms gives no frames, no wakeups and no presents",
          "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  addRect({.scene = scene,
           .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
           .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto loop = createLoop({.platform = platform,
                          .window = window,
                          .scene = scene,
                          .beforeRaster = {}});
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto before = loop->counters();

  REQUIRE(loop->pumpFor(LONG_IDLE_WINDOW).has_value());

  CHECK(loop->counters().loopWakeups == before.loopWakeups);
  CHECK(loop->counters().framesProduced == before.framesProduced);
  CHECK(loop->counters().framesPresented == before.framesPresented);
}

TEST_CASE(
    "a lost wake-up still presents the frame through the completion check",
    "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  const auto node = addRect(
      {.scene = scene,
       .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
       .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto gate = std::atomic<bool>{false};
  auto armed = std::atomic<bool>{false};
  auto loop =
      createLoop({.platform = platform,
                  .window = window,
                  .scene = scene,
                  .beforeRaster = [&gate, &armed](std::vector<std::byte>&) {
                    if (armed.exchange(false)) {
                      gate.wait(false);
                    }
                  }});
  const auto openOnExit = OpenOnExit{gate};
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto base = loop->counters().framesPresented;

  armed.store(true);
  REQUIRE(scene
              .setFill(node,
                       Color{.red = 10, .green = 80, .blue = 90, .alpha = 255})
              .has_value());
  REQUIRE(loop->pumpFor(std::chrono::milliseconds{0}).has_value());
  REQUIRE(loop->frameInFlight());
  openGate(gate);

  auto events = std::vector<Event>{};
  const auto deadline = Clock::now() + PRESENT_DEADLINE;
  auto consumed = false;
  while (!consumed) {
    REQUIRE(Clock::now() < deadline);
    events.clear();
    REQUIRE(platform.pollEvents(events).has_value());
    consumed = std::ranges::any_of(events, [](const Event& event) {
      return std::holds_alternative<WakeRequested>(event);
    });
  }

  const auto begin = Clock::now();
  REQUIRE(loop->pumpFor(WATCHDOG).has_value());
  const auto elapsed = Clock::now() - begin;
  CHECK(loop->counters().framesPresented == base + 1U);
  CHECK(elapsed < LOST_WAKE_LIMIT);
}

TEST_CASE("a raster error is returned once and the next frame presents",
          "[app]")
{
  auto platform = startOffscreen();
  const auto window = openHidden(platform);
  auto scene = makeScene();
  const auto node = addRect(
      {.scene = scene,
       .box = nacar::Frame{.x = 0, .y = 0, .width = 32, .height = 24},
       .fill = Color{.red = 200, .green = 30, .blue = 30, .alpha = 255}});
  auto armed = std::atomic<bool>{false};
  auto loop =
      createLoop({.platform = platform,
                  .window = window,
                  .scene = scene,
                  .beforeRaster = [&armed](std::vector<std::byte>& pixels) {
                    if (armed.exchange(false)) {
                      pixels.clear();
                    }
                  }});
  pumpUntilPresented(*loop, 1);
  settle(*loop);
  const auto base = loop->counters().framesPresented;

  armed.store(true);
  REQUIRE(scene
              .setFill(node,
                       Color{.red = 10, .green = 80, .blue = 90, .alpha = 255})
              .has_value());
  const auto failed = loop->pumpFor(PRESENT_DEADLINE);
  REQUIRE(!failed.has_value());
  CHECK(failed.error().definition == &nacar::render_errors::INVALID_TARGET);
  CHECK(!loop->frameInFlight());
  CHECK(loop->counters().framesPresented == base);

  REQUIRE(scene
              .setFill(node,
                       Color{.red = 30, .green = 220, .blue = 40, .alpha = 255})
              .has_value());
  pumpUntilPresented(*loop, base + 1);
  const auto golden = goldenFor({.scene = scene, .width = 32, .height = 24});
  expectPixelIs({.surface = surfaceOfOnlyWindow(), .x = 16, .y = 12}, golden);
}
