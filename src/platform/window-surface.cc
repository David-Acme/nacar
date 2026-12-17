#include "platform/platform-errors.hxx"
#include "platform/platform-state.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <tl/expected.hpp>

namespace nacar::platform
{
namespace
{
constexpr auto RGBA_BYTES = std::size_t{4};

bool isWellFormed(const PixelView& view)
{
  if (view.width < 0 || view.height < 0) {
    return false;
  }
  const auto rowBytes = static_cast<std::size_t>(view.width) * RGBA_BYTES;
  if (view.stride < rowBytes ||
      view.stride > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
    return false;
  }
  return view.height == 0 ||
         view.stride <=
             view.pixels.size() / static_cast<std::size_t>(view.height);
}

bool isInside(const PixelRect& rect, const SDL_Surface& surface)
{
  const auto right = static_cast<std::int64_t>(rect.x) + rect.width;
  const auto bottom = static_cast<std::int64_t>(rect.y) + rect.height;
  return rect.x >= 0 && rect.y >= 0 && rect.width >= 0 && rect.height >= 0 &&
         right <= surface.w && bottom <= surface.h;
}

bool isEmpty(const PixelRect& rect)
{
  return rect.width == 0 || rect.height == 0;
}

struct RectCopy
{
  const PixelView& view;
  const PixelRect& rect;
  const SDL_Surface& surface;
};

bool convertRect(RectCopy copy)
{
  const auto& [view, rect, surface] = copy;
  const auto bytesPerPixel =
      static_cast<std::size_t>(SDL_BYTESPERPIXEL(surface.format));
  const auto* source = view.pixels.data() +
                       static_cast<std::size_t>(rect.y) * view.stride +
                       static_cast<std::size_t>(rect.x) * RGBA_BYTES;
  auto* destination = static_cast<std::byte*>(surface.pixels) +
                      static_cast<std::size_t>(rect.y) *
                          static_cast<std::size_t>(surface.pitch) +
                      static_cast<std::size_t>(rect.x) * bytesPerPixel;
  return SDL_ConvertPixels(rect.width, rect.height, SDL_PIXELFORMAT_RGBA32,
                           source, static_cast<int>(view.stride),
                           surface.format, destination, surface.pitch);
}
}

Result<void> Platform::present(PresentDesc desc)
{
  const auto& view = desc.view;
  const auto rects = desc.rects;
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  auto& state = **active;
  if (!isWellFormed(view)) {
    return fail(platform_errors::INVALID_PIXEL_VIEW);
  }
  const auto slot = detail::findWindow(state, desc.window);
  if (!slot) {
    return tl::unexpected{slot.error()};
  }
  auto* window = (*slot)->window;
  auto* surface = SDL_GetWindowSurface(window);
  if (surface == nullptr) {
    return fail(platform_errors::WINDOW_FAILED, SDL_GetError());
  }
  if (surface->w != view.width || surface->h != view.height) {
    return fail(platform_errors::SURFACE_MISMATCH);
  }
  for (const auto& rect : rects) {
    if (!isInside(rect, *surface)) {
      return fail(platform_errors::INVALID_PRESENT_RECT);
    }
  }
  state.presentRects.clear();
  const auto mustLock = SDL_MUSTLOCK(surface);
  if (mustLock && !SDL_LockSurface(surface)) {
    return fail(platform_errors::WINDOW_FAILED, SDL_GetError());
  }
  for (const auto& rect : rects) {
    if (isEmpty(rect)) {
      continue;
    }
    if (!convertRect(RectCopy{
            .view = view,
            .rect = rect,
            .surface = *surface,
        })) {
      const auto message = std::string{SDL_GetError()};
      if (mustLock) {
        SDL_UnlockSurface(surface);
      }
      return fail(platform_errors::WINDOW_FAILED, message);
    }
    state.presentRects.push_back(SDL_Rect{
        .x = rect.x,
        .y = rect.y,
        .w = rect.width,
        .h = rect.height,
    });
  }
  if (mustLock) {
    SDL_UnlockSurface(surface);
  }
  if (state.presentRects.empty()) {
    return {};
  }
  if (!SDL_UpdateWindowSurfaceRects(window, state.presentRects.data(),
                                    static_cast<int>(
                                        state.presentRects.size()))) {
    return fail(platform_errors::WINDOW_FAILED, SDL_GetError());
  }
  return {};
}
}
