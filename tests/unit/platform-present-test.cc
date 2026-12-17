#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <utility>
#include <vector>

namespace
{
using nacar::platform::PixelRect;
using nacar::platform::PixelView;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
namespace platform_errors = nacar::platform_errors;

constexpr auto WIDTH = 8;
constexpr auto HEIGHT = 6;
constexpr auto STRIDE = static_cast<std::size_t>(WIDTH) * 4U;
constexpr auto SENTINEL = std::uint8_t{9};

Platform startOffscreen()
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE(started.has_value());
  return std::move(started.value());
}

WindowId openWindow(Platform& platform)
{
  auto id = platform.createWindow(WindowDesc{.title = "present",
                                             .width = WIDTH,
                                             .height = HEIGHT,
                                             .resizable = false,
                                             .hidden = true});
  REQUIRE(id.has_value());
  return *id;
}

SDL_Surface* surfaceOf(WindowId)
{
  auto count = 0;
  auto* windows = SDL_GetWindows(&count);
  REQUIRE(windows != nullptr);
  REQUIRE(count == 1);
  auto* surface = SDL_GetWindowSurface(windows[0]);
  SDL_free(static_cast<void*>(windows));
  REQUIRE(surface != nullptr);
  return surface;
}

std::vector<std::byte> gradientPixels()
{
  auto pixels = std::vector<std::byte>(STRIDE * HEIGHT);
  for (auto y = 0; y < HEIGHT; ++y) {
    for (auto x = 0; x < WIDTH; ++x) {
      const auto at = static_cast<std::size_t>(y) * STRIDE +
                      static_cast<std::size_t>(x) * 4U;
      pixels[at] = static_cast<std::byte>(x * 10);
      pixels[at + 1] = static_cast<std::byte>(y * 20);
      pixels[at + 2] = std::byte{77};
      pixels[at + 3] = std::byte{255};
    }
  }
  return pixels;
}

PixelView viewOf(const std::vector<std::byte>& pixels)
{
  return PixelView{
      .pixels = std::span<const std::byte>{pixels},
      .width = WIDTH,
      .height = HEIGHT,
      .stride = STRIDE,
  };
}

void fillSurface(SDL_Surface* surface)
{
  REQUIRE(SDL_FillSurfaceRect(surface, nullptr,
                              SDL_MapSurfaceRGB(surface, SENTINEL, SENTINEL,
                                                SENTINEL)));
}

struct PixelAt
{
  SDL_Surface* surface;
  int x;
  int y;
};

struct Rgb
{
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
};

Rgb readPixel(PixelAt at)
{
  const auto& [surface, x, y] = at;
  auto color = Rgb{};
  auto alpha = std::uint8_t{0};
  REQUIRE(SDL_ReadSurfacePixel(surface, x, y, &color.red, &color.green,
                               &color.blue, &alpha));
  return color;
}
}

TEST_CASE("present copies only the given rect and converts RGBA to the surface")
{
  auto platform = startOffscreen();
  const auto id = openWindow(platform);
  auto* surface = surfaceOf(id);
  fillSurface(surface);
  const auto pixels = gradientPixels();
  const auto rects =
      std::vector<PixelRect>{{.x = 2, .y = 1, .width = 3, .height = 2}};

  const auto presented =
      platform.present({.window = id, .view = viewOf(pixels), .rects = rects});

  REQUIRE(presented.has_value());
  for (auto y = 0; y < HEIGHT; ++y) {
    for (auto x = 0; x < WIDTH; ++x) {
      const auto pixel = readPixel({.surface = surface, .x = x, .y = y});
      const auto inside = x >= 2 && x < 5 && y >= 1 && y < 3;
      if (inside) {
        CHECK(pixel.red == x * 10);
        CHECK(pixel.green == y * 20);
        CHECK(pixel.blue == 77);
      }
      else {
        CHECK(pixel.red == SENTINEL);
        CHECK(pixel.green == SENTINEL);
        CHECK(pixel.blue == SENTINEL);
      }
    }
  }
}

TEST_CASE("present with no rects leaves the surface unchanged")
{
  auto platform = startOffscreen();
  const auto id = openWindow(platform);
  auto* surface = surfaceOf(id);
  fillSurface(surface);
  const auto pixels = gradientPixels();

  REQUIRE(platform
              .present({.window = id,
                        .view = viewOf(pixels),
                        .rects = std::vector<PixelRect>{}})
              .has_value());

  const auto pixel = readPixel({.surface = surface, .x = 0, .y = 0});
  CHECK(pixel.red == SENTINEL);
}

TEST_CASE("present rejects a view whose size is not the surface size")
{
  auto platform = startOffscreen();
  const auto id = openWindow(platform);
  const auto pixels = std::vector<std::byte>(std::size_t{4} * 4U * 4U);
  const auto view = PixelView{
      .pixels = std::span<const std::byte>{pixels},
      .width = 4,
      .height = 4,
      .stride = 16,
  };

  const auto presented = platform.present(
      {.window = id, .view = view, .rects = std::vector<PixelRect>{}});

  REQUIRE_FALSE(presented.has_value());
  CHECK(nacar::is(presented.error(), platform_errors::SURFACE_MISMATCH));
}

TEST_CASE("present rejects a stride too small or a buffer too short")
{
  auto platform = startOffscreen();
  const auto id = openWindow(platform);
  const auto pixels = gradientPixels();
  auto narrow = viewOf(pixels);
  narrow.stride = STRIDE - 1U;
  auto shortBuffer = viewOf(pixels);
  shortBuffer.pixels = shortBuffer.pixels.first(STRIDE * HEIGHT - 1U);

  const auto narrowResult = platform.present(
      {.window = id, .view = narrow, .rects = std::vector<PixelRect>{}});
  const auto shortResult = platform.present(
      {.window = id, .view = shortBuffer, .rects = std::vector<PixelRect>{}});

  REQUIRE_FALSE(narrowResult.has_value());
  CHECK(nacar::is(narrowResult.error(), platform_errors::INVALID_PIXEL_VIEW));
  REQUIRE_FALSE(shortResult.has_value());
  CHECK(nacar::is(shortResult.error(), platform_errors::INVALID_PIXEL_VIEW));
}

TEST_CASE("present rejects a rect that is negative or outside the surface")
{
  auto platform = startOffscreen();
  const auto id = openWindow(platform);
  const auto pixels = gradientPixels();
  const auto outside =
      std::vector<PixelRect>{{.x = 6, .y = 4, .width = 4, .height = 4}};
  const auto negative =
      std::vector<PixelRect>{{.x = -1, .y = 0, .width = 2, .height = 2}};

  const auto beyond = platform.present(
      {.window = id, .view = viewOf(pixels), .rects = outside});
  const auto below = platform.present(
      {.window = id, .view = viewOf(pixels), .rects = negative});

  REQUIRE_FALSE(beyond.has_value());
  CHECK(nacar::is(beyond.error(), platform_errors::INVALID_PRESENT_RECT));
  REQUIRE_FALSE(below.has_value());
  CHECK(nacar::is(below.error(), platform_errors::INVALID_PRESENT_RECT));
}
