#include "platform-move.hxx"
#include "platform/events.hxx"
#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
namespace platform_errors = nacar::platform_errors;
using nacar::platform::test::moveOutOf;

template <typename T>
bool refusedOffThread(const nacar::Result<T>& result)
{
  return !result.has_value() &&
         nacar::is(result.error(), platform_errors::WRONG_THREAD);
}

Platform startWith(const char* driver)
{
  auto started = Platform::start(PlatformDesc{.videoDriver = driver});
  REQUIRE(started.has_value());
  return std::move(started.value());
}
}

TEST_CASE("start makes the requested headless driver the active driver")
{
  const auto driver = std::string{"offscreen"};
  const auto started = Platform::start(PlatformDesc{.videoDriver = driver});

  REQUIRE(started.has_value());
  CHECK(std::string{SDL_GetCurrentVideoDriver()} == driver);
}

TEST_CASE("start makes the dummy driver the active driver when asked")
{
  const auto started = Platform::start(PlatformDesc{.videoDriver = "dummy"});

  REQUIRE(started.has_value());
  CHECK(std::string{SDL_GetCurrentVideoDriver()} == "dummy");
}

TEST_CASE("start initializes the video and events subsystems and no others")
{
  const auto platform = startWith("offscreen");

  CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0);
  CHECK((SDL_WasInit(SDL_INIT_EVENTS) & SDL_INIT_EVENTS) != 0);
  CHECK(SDL_WasInit(SDL_INIT_AUDIO) == 0);
  CHECK(SDL_WasInit(SDL_INIT_JOYSTICK) == 0);
  CHECK(SDL_WasInit(SDL_INIT_HAPTIC) == 0);
  CHECK(SDL_WasInit(SDL_INIT_CAMERA) == 0);
  CHECK(SDL_WasInit(SDL_INIT_SENSOR) == 0);
}

TEST_CASE("a second start while the first is running is an error")
{
  const auto first = startWith("offscreen");
  const auto second = Platform::start(PlatformDesc{.videoDriver = "offscreen"});

  REQUIRE_FALSE(second.has_value());
  CHECK(nacar::is(second.error(), platform_errors::ALREADY_STARTED));
}

TEST_CASE("destroying the platform shuts the video subsystem down")
{
  {
    const auto platform = startWith("offscreen");
    REQUIRE(SDL_WasInit(SDL_INIT_VIDEO) != 0);
  }

  CHECK(SDL_WasInit(SDL_INIT_VIDEO) == 0);
  CHECK(SDL_WasInit(SDL_INIT_EVENTS) == 0);
}

TEST_CASE("start works again after the previous platform is destroyed")
{
  {
    const auto first = startWith("offscreen");
  }
  const auto second = Platform::start(PlatformDesc{.videoDriver = "offscreen"});

  CHECK(second.has_value());
}

TEST_CASE("an unknown driver fails with the init error and starts nothing")
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "no-such-driver"});

  REQUIRE_FALSE(started.has_value());
  CHECK(nacar::is(started.error(), platform_errors::INIT_FAILED));
  CHECK(started.error().detail.find("not available") != std::string::npos);
  CHECK(SDL_WasInit(SDL_INIT_VIDEO) == 0);
}

TEST_CASE(
    "a driver list that starts another driver is a mismatch and starts nothing")
{
  auto started =
      Platform::start(PlatformDesc{.videoDriver = "no-such-driver,offscreen"});

  REQUIRE_FALSE(started.has_value());
  CHECK(nacar::is(started.error(), platform_errors::DRIVER_MISMATCH));
  CHECK(SDL_WasInit(SDL_INIT_VIDEO) == 0);
}

TEST_CASE("a moved platform keeps running and its source reports not started")
{
  auto source = startWith("offscreen");
  const auto target = moveOutOf(source);

  const auto metrics = source.windowMetrics(nacar::platform::WindowId{});
  REQUIRE_FALSE(metrics.has_value());
  CHECK(nacar::is(metrics.error(), platform_errors::NOT_STARTED));
  CHECK(SDL_WasInit(SDL_INIT_VIDEO) != 0);
  CHECK(target.skippedEventCount().has_value());
}

TEST_CASE("window and skip-count calls on a moved-from platform are errors")
{
  auto source = startWith("offscreen");
  const auto target = moveOutOf(source);
  const auto id = WindowId{};

  const auto created =
      source.createWindow(WindowDesc{.title = "x", .width = 10, .height = 10});
  const auto destroyed = source.destroyWindow(id);
  const auto titled = source.setTitle(id, "x");
  const auto counted = source.skippedEventCount();

  REQUIRE_FALSE(created.has_value());
  CHECK(nacar::is(created.error(), platform_errors::NOT_STARTED));
  REQUIRE_FALSE(destroyed.has_value());
  CHECK(nacar::is(destroyed.error(), platform_errors::NOT_STARTED));
  REQUIRE_FALSE(titled.has_value());
  CHECK(nacar::is(titled.error(), platform_errors::NOT_STARTED));
  REQUIRE_FALSE(counted.has_value());
  CHECK(nacar::is(counted.error(), platform_errors::NOT_STARTED));
  CHECK(target.skippedEventCount().has_value());
}

TEST_CASE("move assignment hands the running platform to the target")
{
  auto source = startWith("offscreen");
  auto target = Platform{std::move(source)};
  source = std::move(target);

  CHECK(source.skippedEventCount().has_value());
  auto events = std::vector<nacar::platform::Event>{};
  CHECK(source.pollEvents(events).has_value());
  CHECK(SDL_WasInit(SDL_INIT_VIDEO) != 0);
}

TEST_CASE(
    "calls from a second thread are refused and the owner keeps the platform")
{
  auto platform = startWith("offscreen");
  auto refused = std::vector<bool>{};

  auto worker = std::thread{[&platform, &refused] {
    auto events = std::vector<nacar::platform::Event>{};
    refused.push_back(refusedOffThread(platform.createWindow(
        WindowDesc{.title = "x", .width = 10, .height = 10})));
    refused.push_back(refusedOffThread(platform.pollEvents(events)));
    refused.push_back(refusedOffThread(platform.skippedEventCount()));
  }};
  worker.join();

  CHECK(refused == std::vector<bool>{true, true, true});
  CHECK(platform.skippedEventCount().has_value());
  const auto window = platform.createWindow(
      WindowDesc{.title = "x", .width = 10, .height = 10});
  REQUIRE(window.has_value());
  CHECK(platform.destroyWindow(window.value()).has_value());
}

TEST_CASE("destroying the platform on a second thread leaves SDL running")
{
  auto platform = std::make_unique<Platform>(startWith("offscreen"));

  auto worker =
      std::thread{[owned = std::move(platform)]() mutable { owned.reset(); }};
  worker.join();

  CHECK(SDL_WasInit(SDL_INIT_VIDEO) != 0);
  const auto restarted =
      Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE_FALSE(restarted.has_value());
  CHECK(nacar::is(restarted.error(), platform_errors::ALREADY_STARTED));
  SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

TEST_CASE("a platform is move constructible and not copyable")
{
  CHECK(std::is_nothrow_move_constructible_v<Platform>);
  CHECK(std::is_nothrow_move_assignable_v<Platform>);
  CHECK_FALSE(std::is_copy_constructible_v<Platform>);
  CHECK_FALSE(std::is_copy_assignable_v<Platform>);
}
