#include "platform-move.hxx"
#include "platform/events.hxx"
#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"

#include <SDL3/SDL_events.h>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <utility>
#include <vector>

namespace
{
using nacar::platform::Event;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::QuitRequested;
namespace platform_errors = nacar::platform_errors;
using nacar::platform::test::moveOutOf;
using Clock = std::chrono::steady_clock;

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
}

TEST_CASE("waitEvents with no events returns none after about the timeout")
{
  auto platform = startOffscreen();
  drainAll(platform);
  auto events = std::vector<Event>{};
  const auto timeout = std::chrono::milliseconds{60};

  const auto begin = Clock::now();
  const auto waited = platform.waitEvents(events, timeout);
  const auto elapsed = Clock::now() - begin;

  REQUIRE(waited.has_value());
  CHECK(events.empty());
  CHECK(elapsed >= timeout * 3 / 4);
  CHECK(elapsed < timeout + std::chrono::seconds{5});
}

TEST_CASE("waitEvents returns a queued event without waiting for the timeout")
{
  auto platform = startOffscreen();
  drainAll(platform);
  auto quit = SDL_Event{};
  quit.type = SDL_EVENT_QUIT;
  REQUIRE(SDL_PushEvent(&quit));
  auto events = std::vector<Event>{};

  const auto begin = Clock::now();
  const auto waited = platform.waitEvents(events, std::chrono::seconds{30});
  const auto elapsed = Clock::now() - begin;

  REQUIRE(waited.has_value());
  REQUIRE(events.size() == 1);
  CHECK(std::get<QuitRequested>(events[0]) == QuitRequested{});
  CHECK(elapsed < std::chrono::seconds{5});
}

TEST_CASE("waitEvents returns every event queued when it wakes")
{
  auto platform = startOffscreen();
  drainAll(platform);
  auto quit = SDL_Event{};
  quit.type = SDL_EVENT_QUIT;
  REQUIRE(SDL_PushEvent(&quit));
  REQUIRE(SDL_PushEvent(&quit));
  auto events = std::vector<Event>{};

  const auto waited = platform.waitEvents(events, std::chrono::seconds{30});

  REQUIRE(waited.has_value());
  CHECK(events.size() == 2);
}

TEST_CASE("waitEvents with a zero timeout returns at once")
{
  auto platform = startOffscreen();
  drainAll(platform);
  auto events = std::vector<Event>{};

  const auto begin = Clock::now();
  const auto waited = platform.waitEvents(events, std::chrono::milliseconds{0});
  const auto elapsed = Clock::now() - begin;

  REQUIRE(waited.has_value());
  CHECK(events.empty());
  CHECK(elapsed < std::chrono::seconds{5});
}

TEST_CASE("waitEvents rejects a negative timeout")
{
  auto platform = startOffscreen();
  auto events = std::vector<Event>{};

  const auto waited =
      platform.waitEvents(events, std::chrono::milliseconds{-1});

  REQUIRE_FALSE(waited.has_value());
  CHECK(nacar::is(waited.error(), platform_errors::INVALID_TIMEOUT));
  CHECK(events.empty());
}

TEST_CASE("waitEvents on an unstarted platform is an error")
{
  auto source = startOffscreen();
  const auto target = moveOutOf(source);
  auto events = std::vector<Event>{};

  const auto waited = source.waitEvents(events, std::chrono::milliseconds{0});

  REQUIRE_FALSE(waited.has_value());
  CHECK(nacar::is(waited.error(), platform_errors::NOT_STARTED));
}
