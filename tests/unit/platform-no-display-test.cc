#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"

#include <SDL3/SDL_init.h>
#include <SDL3/SDL_stdinc.h>
#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>

namespace
{
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
namespace platform_errors = nacar::platform_errors;
}

TEST_CASE(
    "start without a driver name and without a display fails with no-display")
{
  const auto started = Platform::start(PlatformDesc{});

  REQUIRE_FALSE(started.has_value());
  CHECK(nacar::is(started.error(), platform_errors::NO_DISPLAY));
}

TEST_CASE("a video driver named by the environment that cannot start fails "
          "with init-failed")
{
  static_cast<void>(
      SDL_setenv_unsafe("SDL_VIDEODRIVER", "nacar-missing-driver", 1));
  const auto started = Platform::start(PlatformDesc{});
  static_cast<void>(SDL_unsetenv_unsafe("SDL_VIDEODRIVER"));

  REQUIRE_FALSE(started.has_value());
  CHECK(nacar::is(started.error(), platform_errors::INIT_FAILED));
}

TEST_CASE("a failed start without a display leaves no subsystem running")
{
  static_cast<void>(Platform::start(PlatformDesc{}));

  CHECK(SDL_WasInit(SDL_INIT_VIDEO) == 0);
  CHECK(SDL_WasInit(SDL_INIT_EVENTS) == 0);
  const auto offscreen =
      Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  CHECK(offscreen.has_value());
}
