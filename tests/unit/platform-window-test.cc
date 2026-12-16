#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
namespace platform_errors = nacar::platform_errors;

Platform startOffscreen()
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE(started.has_value());
  return std::move(started.value());
}

WindowDesc hiddenWindow(double width, double height)
{
  return WindowDesc{.title = "window",
                    .width = width,
                    .height = height,
                    .resizable = true,
                    .hidden = true};
}

SDL_Window* sdlWindowAt(std::size_t index)
{
  auto count = 0;
  auto* windows = SDL_GetWindows(&count);
  REQUIRE(windows != nullptr);
  REQUIRE(static_cast<std::size_t>(count) > index);
  auto* window = windows[index];
  SDL_free(static_cast<void*>(windows));
  return window;
}
}

TEST_CASE("createWindow reports the requested logical size and display scale")
{
  auto platform = startOffscreen();
  auto id = platform.createWindow(hiddenWindow(640, 480));
  REQUIRE(id.has_value());

  const auto metrics = platform.windowMetrics(id.value());

  REQUIRE(metrics.has_value());
  CHECK(metrics->width == 640);
  CHECK(metrics->height == 480);
  CHECK(metrics->pixelWidth == 640);
  CHECK(metrics->pixelHeight == 480);
  CHECK(metrics->displayScale == SDL_GetWindowDisplayScale(sdlWindowAt(0)));
}

TEST_CASE("createWindow accepts the smallest and the largest logical edge")
{
  auto platform = startOffscreen();

  CHECK(platform.createWindow(hiddenWindow(1, 1)).has_value());
  CHECK(platform.createWindow(hiddenWindow(16384, 1)).has_value());
}

TEST_CASE(
    "createWindow rejects sizes that are not positive whole bounded numbers")
{
  auto platform = startOffscreen();
  const auto sizes =
      std::vector<double>{0,
                          -1,
                          0.5,
                          1.5,
                          16385,
                          std::numeric_limits<double>::quiet_NaN(),
                          std::numeric_limits<double>::infinity(),
                          -std::numeric_limits<double>::infinity()};

  for (const auto size : sizes) {
    const auto width = platform.createWindow(hiddenWindow(size, 100));
    REQUIRE_FALSE(width.has_value());
    CHECK(nacar::is(width.error(), platform_errors::INVALID_WINDOW_SIZE));
    const auto height = platform.createWindow(hiddenWindow(100, size));
    REQUIRE_FALSE(height.has_value());
    CHECK(nacar::is(height.error(), platform_errors::INVALID_WINDOW_SIZE));
  }
}

TEST_CASE("createWindow rejects titles that are not UTF-8 or contain NUL")
{
  auto platform = startOffscreen();

  auto invalid = hiddenWindow(100, 100);
  invalid.title = "bad \xFF byte";
  const auto badUtf8 = platform.createWindow(invalid);
  REQUIRE_FALSE(badUtf8.has_value());
  CHECK(nacar::is(badUtf8.error(), platform_errors::INVALID_TEXT));

  auto withNul = hiddenWindow(100, 100);
  withNul.title = std::string{"a\0b", 3};
  const auto nul = platform.createWindow(withNul);
  REQUIRE_FALSE(nul.has_value());
  CHECK(nacar::is(nul.error(), platform_errors::INVALID_TEXT));
}

TEST_CASE("createWindow passes the resizable and hidden flags to SDL")
{
  auto platform = startOffscreen();
  auto desc = hiddenWindow(200, 100);
  desc.resizable = false;
  desc.hidden = true;
  REQUIRE(platform.createWindow(desc).has_value());

  const auto flags = SDL_GetWindowFlags(sdlWindowAt(0));

  CHECK((flags & SDL_WINDOW_RESIZABLE) == 0);
  CHECK((flags & SDL_WINDOW_HIDDEN) != 0);
}

TEST_CASE("setTitle changes the title of the SDL window")
{
  auto platform = startOffscreen();
  const auto id = platform.createWindow(hiddenWindow(100, 100));
  REQUIRE(id.has_value());

  const auto title = std::string{"h\xC3\xA9llo \xE6\x97\xA5\xE6\x9C\xAC"};
  const auto updated = platform.setTitle(id.value(), title);

  CHECK(updated.has_value());
  CHECK(std::string{SDL_GetWindowTitle(sdlWindowAt(0))} == title);
}

TEST_CASE("setTitle rejects text that is not UTF-8")
{
  auto platform = startOffscreen();
  const auto id = platform.createWindow(hiddenWindow(100, 100));
  REQUIRE(id.has_value());

  const auto updated = platform.setTitle(id.value(), "\xC3");

  REQUIRE_FALSE(updated.has_value());
  CHECK(nacar::is(updated.error(), platform_errors::INVALID_TEXT));
}

TEST_CASE("destroyWindow makes its id stale everywhere")
{
  auto platform = startOffscreen();
  const auto id = platform.createWindow(hiddenWindow(100, 100));
  REQUIRE(id.has_value());

  REQUIRE(platform.destroyWindow(id.value()).has_value());

  const auto metrics = platform.windowMetrics(id.value());
  REQUIRE_FALSE(metrics.has_value());
  CHECK(nacar::is(metrics.error(), platform_errors::UNKNOWN_WINDOW));
  const auto title = platform.setTitle(id.value(), "again");
  REQUIRE_FALSE(title.has_value());
  CHECK(nacar::is(title.error(), platform_errors::UNKNOWN_WINDOW));
  const auto destroyed = platform.destroyWindow(id.value());
  REQUIRE_FALSE(destroyed.has_value());
  CHECK(nacar::is(destroyed.error(), platform_errors::UNKNOWN_WINDOW));
}

TEST_CASE("a reused slot gets a new generation so the old id stays stale")
{
  auto platform = startOffscreen();
  const auto first = platform.createWindow(hiddenWindow(100, 100));
  REQUIRE(first.has_value());
  REQUIRE(platform.destroyWindow(first.value()).has_value());

  const auto second = platform.createWindow(hiddenWindow(120, 110));

  REQUIRE(second.has_value());
  CHECK(second->index == first->index);
  CHECK(second->generation != first->generation);
  CHECK(platform.windowMetrics(second.value()).has_value());
  const auto stale = platform.windowMetrics(first.value());
  REQUIRE_FALSE(stale.has_value());
  CHECK(nacar::is(stale.error(), platform_errors::UNKNOWN_WINDOW));
}

TEST_CASE("an id that was never issued is unknown")
{
  auto platform = startOffscreen();
  const auto id = platform.createWindow(hiddenWindow(100, 100));
  REQUIRE(id.has_value());

  const auto outOfRange =
      platform.windowMetrics(WindowId{.index = 7, .generation = 1});
  REQUIRE_FALSE(outOfRange.has_value());
  CHECK(nacar::is(outOfRange.error(), platform_errors::UNKNOWN_WINDOW));
  const auto zeroed = platform.windowMetrics(WindowId{});
  REQUIRE_FALSE(zeroed.has_value());
  CHECK(nacar::is(zeroed.error(), platform_errors::UNKNOWN_WINDOW));
  const auto wrongGeneration = platform.windowMetrics(
      WindowId{.index = id->index, .generation = id->generation + 1});
  REQUIRE_FALSE(wrongGeneration.has_value());
  CHECK(nacar::is(wrongGeneration.error(), platform_errors::UNKNOWN_WINDOW));
}

TEST_CASE("destroying the platform destroys the windows it created")
{
  {
    auto platform = startOffscreen();
    REQUIRE(platform.createWindow(hiddenWindow(100, 100)).has_value());
    REQUIRE(platform.createWindow(hiddenWindow(100, 100)).has_value());
    auto count = 0;
    auto* windows = SDL_GetWindows(&count);
    SDL_free(static_cast<void*>(windows));
    REQUIRE(count == 2);
  }

  auto platform = startOffscreen();
  auto count = 0;
  auto* windows = SDL_GetWindows(&count);
  SDL_free(static_cast<void*>(windows));
  CHECK(count == 0);
}
