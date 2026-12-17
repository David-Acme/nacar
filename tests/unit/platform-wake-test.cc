#include "platform-move.hxx"
#include "platform/events.hxx"
#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace
{
using nacar::platform::Event;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WakeRequested;
using nacar::platform::WindowDesc;
using nacar::platform::WindowExposed;
using nacar::platform::WindowId;
namespace platform_errors = nacar::platform_errors;
using nacar::platform::test::moveOutOf;

Platform startOffscreen()
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE(started.has_value());
  return std::move(started.value());
}

void drainAll(Platform& platform)
{
  auto events = std::vector<Event>{};
  REQUIRE(platform.pollEvents(events).has_value());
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

WindowId openWindow(Platform& platform)
{
  auto id = platform.createWindow(WindowDesc{.title = "wake",
                                             .width = 64,
                                             .height = 48,
                                             .resizable = true,
                                             .hidden = true});
  REQUIRE(id.has_value());
  return *id;
}
}

TEST_CASE("a waker used from another thread unblocks an untimed wait")
{
  auto platform = startOffscreen();
  drainAll(platform);
  const auto waker = platform.waker();
  REQUIRE(waker.has_value());
  auto woke = false;

  auto thread =
      std::thread{[&woke, &waker] { woke = waker->wake().has_value(); }};
  auto events = std::vector<Event>{};
  const auto waited = platform.waitEvents(events);
  thread.join();

  REQUIRE(waited.has_value());
  CHECK(woke);
  REQUIRE(events.size() == 1);
  CHECK(std::get<WakeRequested>(events[0]) == WakeRequested{});
}

TEST_CASE("a wake-up is not counted as a skipped event")
{
  auto platform = startOffscreen();
  drainAll(platform);
  const auto before = platform.skippedEventCount();
  REQUIRE(before.has_value());
  const auto waker = platform.waker();
  REQUIRE(waker.has_value());
  REQUIRE(waker->wake().has_value());
  auto events = std::vector<Event>{};

  REQUIRE(platform.pollEvents(events).has_value());

  REQUIRE(events.size() == 1);
  CHECK(platform.skippedEventCount().value() == before.value());
}

TEST_CASE("an expose event for the window is translated to WindowExposed")
{
  auto platform = startOffscreen();
  drainAll(platform);
  const auto id = openWindow(platform);
  drainAll(platform);
  auto expose = SDL_Event{};
  expose.window.type = SDL_EVENT_WINDOW_EXPOSED;
  expose.window.windowID = SDL_GetWindowID(onlyWindow());
  REQUIRE(SDL_PushEvent(&expose));
  auto events = std::vector<Event>{};

  REQUIRE(platform.pollEvents(events).has_value());

  REQUIRE(events.size() == 1);
  CHECK(std::get<WindowExposed>(events[0]) == WindowExposed{.window = id});
}

TEST_CASE("waker on an unstarted platform is an error")
{
  auto source = startOffscreen();
  const auto target = moveOutOf(source);

  const auto waker = source.waker();

  REQUIRE_FALSE(waker.has_value());
  CHECK(nacar::is(waker.error(), platform_errors::NOT_STARTED));
}

TEST_CASE("waitEvents without a timeout on an unstarted platform is an error")
{
  auto source = startOffscreen();
  const auto target = moveOutOf(source);
  auto events = std::vector<Event>{};

  const auto waited = source.waitEvents(events);

  REQUIRE_FALSE(waited.has_value());
  CHECK(nacar::is(waited.error(), platform_errors::NOT_STARTED));
}
