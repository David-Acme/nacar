#include "platform/platform.hxx"

#include "platform/platform-errors.hxx"
#include "platform/platform-state.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::platform
{
namespace
{
constexpr auto MAX_WINDOW_EDGE = 16384.0;
constexpr auto SDL_SUBSYSTEMS = SDL_INIT_VIDEO | SDL_INIT_EVENTS;

bool isWholeEdge(double value)
{
  return std::isfinite(value) && value >= 1 && value <= MAX_WINDOW_EDGE &&
         std::floor(value) == value;
}
}

namespace detail
{
Result<PlatformState*> activeState(const std::unique_ptr<PlatformState>& state)
{
  if (!state) {
    return fail(platform_errors::NOT_STARTED);
  }
  if (std::this_thread::get_id() != state->owner) {
    return fail(platform_errors::WRONG_THREAD);
  }
  return state.get();
}

bool isSafeText(std::string_view text)
{
  return isValidUtf8(text) && text.find('\0') == std::string_view::npos;
}

Result<WindowSlot*> findWindow(PlatformState& state, WindowId id)
{
  if (id.index >= state.windows.size()) {
    return fail(platform_errors::UNKNOWN_WINDOW);
  }
  auto& slot = state.windows[id.index];
  if (!slot.live || slot.generation != id.generation) {
    return fail(platform_errors::UNKNOWN_WINDOW);
  }
  return &slot;
}

Result<WindowMetrics> metricsOf(PlatformState& state, WindowId id)
{
  const auto slot = findWindow(state, id);
  if (!slot) {
    return tl::unexpected{slot.error()};
  }
  auto width = 0;
  auto height = 0;
  auto pixelWidth = 0;
  auto pixelHeight = 0;
  auto* window = (*slot)->window;
  if (!SDL_GetWindowSize(window, &width, &height) ||
      !SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight)) {
    return fail(platform_errors::WINDOW_FAILED, SDL_GetError());
  }
  return WindowMetrics{.width = width,
                       .height = height,
                       .pixelWidth = pixelWidth,
                       .pixelHeight = pixelHeight,
                       .displayScale = SDL_GetWindowDisplayScale(window)};
}

std::optional<WindowId> windowIdOf(const PlatformState& state,
                                   SDL_WindowID sdlId)
{
  for (auto index = std::size_t{0}; index < state.windows.size(); ++index) {
    const auto& slot = state.windows[index];
    if (slot.live && SDL_GetWindowID(slot.window) == sdlId) {
      return WindowId{.index = static_cast<std::uint32_t>(index),
                      .generation = slot.generation};
    }
  }
  return std::nullopt;
}
}

Platform::Platform(std::unique_ptr<PlatformState> state)
    : state_{std::move(state)}
{
}

Platform::Platform(Platform&& other) noexcept : state_{std::move(other.state_)}
{
}

Platform& Platform::operator=(Platform&& other) noexcept
{
  if (this != &other) {
    static_cast<void>(shutdown());
    state_ = std::move(other.state_);
  }
  return *this;
}

Platform::~Platform()
{
  static_cast<void>(shutdown());
}

Result<void> Platform::shutdown()
{
  if (!state_) {
    return {};
  }
  if (std::this_thread::get_id() != state_->owner) {
    return fail(platform_errors::WRONG_THREAD);
  }
  for (auto& slot : state_->windows) {
    if (slot.live) {
      SDL_DestroyWindow(slot.window);
      slot.window = nullptr;
      slot.live = false;
    }
  }
  SDL_QuitSubSystem(SDL_SUBSYSTEMS);
  state_.reset();
  return {};
}

Result<Platform> Platform::start(const PlatformDesc& desc)
{
  if (SDL_WasInit(SDL_INIT_VIDEO) != 0) {
    return fail(platform_errors::ALREADY_STARTED);
  }
  if (desc.videoDriver.empty()) {
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
  }
  else {
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, desc.videoDriver.c_str(),
                            SDL_HINT_OVERRIDE);
  }
  const auto* hint = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);
  const auto namedByEnvironment = hint != nullptr && *hint != '\0';
  if (!SDL_Init(SDL_SUBSYSTEMS)) {
    if (desc.videoDriver.empty() && !namedByEnvironment) {
      return fail(platform_errors::NO_DISPLAY, SDL_GetError());
    }
    return fail(platform_errors::INIT_FAILED, SDL_GetError());
  }
  const auto* active = SDL_GetCurrentVideoDriver();
  if (!desc.videoDriver.empty() &&
      (active == nullptr || desc.videoDriver != active)) {
    SDL_QuitSubSystem(SDL_SUBSYSTEMS);
    return fail(platform_errors::DRIVER_MISMATCH,
                "requested " + desc.videoDriver + ", started " +
                    (active == nullptr ? std::string{"none"} : active));
  }
  const auto wakeType = SDL_RegisterEvents(1);
  if (wakeType == 0) {
    SDL_QuitSubSystem(SDL_SUBSYSTEMS);
    return fail(platform_errors::WAKE_UNAVAILABLE, SDL_GetError());
  }
  auto state = std::make_unique<PlatformState>();
  state->owner = std::this_thread::get_id();
  state->wakeType = wakeType;
  return Platform{std::move(state)};
}

Waker::Waker(std::uint32_t eventType) : eventType_{eventType} {}

Result<void> Waker::wake() const
{
  auto event = SDL_Event{};
  event.type = eventType_;
  if (!SDL_PushEvent(&event)) {
    return fail(platform_errors::WAKE_FAILED, SDL_GetError());
  }
  return {};
}

Result<Waker> Platform::waker() const
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  return Waker{(**active).wakeType};
}

Result<WindowId> Platform::createWindow(const WindowDesc& desc)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  auto& state = **active;
  if (!isWholeEdge(desc.width) || !isWholeEdge(desc.height)) {
    return fail(platform_errors::INVALID_WINDOW_SIZE);
  }
  if (!detail::isSafeText(desc.title)) {
    return fail(platform_errors::INVALID_TEXT);
  }
  auto flags = SDL_WindowFlags{SDL_WINDOW_HIGH_PIXEL_DENSITY};
  if (desc.resizable) {
    flags |= SDL_WINDOW_RESIZABLE;
  }
  if (desc.hidden) {
    flags |= SDL_WINDOW_HIDDEN;
  }
  auto* window =
      SDL_CreateWindow(desc.title.c_str(), static_cast<int>(desc.width),
                       static_cast<int>(desc.height), flags);
  if (window == nullptr) {
    return fail(platform_errors::WINDOW_CREATE_FAILED, SDL_GetError());
  }
  auto slot =
      std::ranges::find_if(state.windows, [](const WindowSlot& candidate) {
        return !candidate.live;
      });
  if (slot == state.windows.end()) {
    state.windows.emplace_back();
    slot = std::prev(state.windows.end());
  }
  slot->window = window;
  slot->live = true;
  slot->generation += 1;
  return WindowId{.index = static_cast<std::uint32_t>(
                      std::distance(state.windows.begin(), slot)),
                  .generation = slot->generation};
}

Result<void> Platform::destroyWindow(WindowId id)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  const auto slot = detail::findWindow(**active, id);
  if (!slot) {
    return tl::unexpected{slot.error()};
  }
  SDL_DestroyWindow((*slot)->window);
  (*slot)->window = nullptr;
  (*slot)->live = false;
  return {};
}

Result<WindowMetrics> Platform::windowMetrics(WindowId id) const
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  return detail::metricsOf(**active, id);
}

Result<void> Platform::setTitle(WindowId id, std::string_view title)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  if (!detail::isSafeText(title)) {
    return fail(platform_errors::INVALID_TEXT);
  }
  const auto slot = detail::findWindow(**active, id);
  if (!slot) {
    return tl::unexpected{slot.error()};
  }
  const auto text = std::string{title};
  if (!SDL_SetWindowTitle((*slot)->window, text.c_str())) {
    return fail(platform_errors::WINDOW_FAILED, SDL_GetError());
  }
  return {};
}
}
