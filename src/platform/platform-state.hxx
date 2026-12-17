#pragma once

#include "platform/platform.hxx"

#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_video.h>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

namespace nacar::platform
{
struct WindowSlot
{
  SDL_Window* window = nullptr;
  std::uint32_t generation = 0;
  bool live = false;
};

struct PlatformState
{
  std::thread::id owner;
  std::vector<WindowSlot> windows;
  std::uint64_t skippedEvents = 0;
  std::uint32_t wakeType = 0;
  std::vector<SDL_Rect> presentRects;
};

namespace detail
{
Result<PlatformState*> activeState(const std::unique_ptr<PlatformState>& state);
bool isSafeText(std::string_view text);
Result<WindowSlot*> findWindow(PlatformState& state, WindowId id);
Result<WindowMetrics> metricsOf(PlatformState& state, WindowId id);
std::optional<WindowId> windowIdOf(const PlatformState& state,
                                   SDL_WindowID sdlId);
}
}
