#include "platform/events.hxx"

#include "platform/platform-errors.hxx"
#include "platform/platform-state.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::platform
{
namespace
{
Key keyOf(SDL_Keycode key)
{
  switch (key) {
    case SDLK_A:
      return Key::a;
    case SDLK_B:
      return Key::b;
    case SDLK_C:
      return Key::c;
    case SDLK_D:
      return Key::d;
    case SDLK_E:
      return Key::e;
    case SDLK_F:
      return Key::f;
    case SDLK_G:
      return Key::g;
    case SDLK_H:
      return Key::h;
    case SDLK_I:
      return Key::i;
    case SDLK_J:
      return Key::j;
    case SDLK_K:
      return Key::k;
    case SDLK_L:
      return Key::l;
    case SDLK_M:
      return Key::m;
    case SDLK_N:
      return Key::n;
    case SDLK_O:
      return Key::o;
    case SDLK_P:
      return Key::p;
    case SDLK_Q:
      return Key::q;
    case SDLK_R:
      return Key::r;
    case SDLK_S:
      return Key::s;
    case SDLK_T:
      return Key::t;
    case SDLK_U:
      return Key::u;
    case SDLK_V:
      return Key::v;
    case SDLK_W:
      return Key::w;
    case SDLK_X:
      return Key::x;
    case SDLK_Y:
      return Key::y;
    case SDLK_Z:
      return Key::z;
    case SDLK_0:
      return Key::digit0;
    case SDLK_1:
      return Key::digit1;
    case SDLK_2:
      return Key::digit2;
    case SDLK_3:
      return Key::digit3;
    case SDLK_4:
      return Key::digit4;
    case SDLK_5:
      return Key::digit5;
    case SDLK_6:
      return Key::digit6;
    case SDLK_7:
      return Key::digit7;
    case SDLK_8:
      return Key::digit8;
    case SDLK_9:
      return Key::digit9;
    case SDLK_RETURN:
      return Key::enter;
    case SDLK_ESCAPE:
      return Key::escape;
    case SDLK_BACKSPACE:
      return Key::backspace;
    case SDLK_DELETE:
      return Key::deleteKey;
    case SDLK_TAB:
      return Key::tab;
    case SDLK_SPACE:
      return Key::space;
    case SDLK_LEFT:
      return Key::left;
    case SDLK_RIGHT:
      return Key::right;
    case SDLK_UP:
      return Key::up;
    case SDLK_DOWN:
      return Key::down;
    case SDLK_HOME:
      return Key::home;
    case SDLK_END:
      return Key::end;
    case SDLK_PAGEUP:
      return Key::pageUp;
    case SDLK_PAGEDOWN:
      return Key::pageDown;
    case SDLK_INSERT:
      return Key::insert;
    case SDLK_LSHIFT:
    case SDLK_RSHIFT:
      return Key::shift;
    case SDLK_LCTRL:
    case SDLK_RCTRL:
      return Key::control;
    case SDLK_LALT:
    case SDLK_RALT:
      return Key::alt;
    case SDLK_LGUI:
    case SDLK_RGUI:
      return Key::meta;
    default:
      return Key::unknown;
  }
}

Modifiers modifiersOf(SDL_Keymod mod)
{
  return Modifiers{.shift = (mod & SDL_KMOD_SHIFT) != 0,
                   .control = (mod & SDL_KMOD_CTRL) != 0,
                   .alt = (mod & SDL_KMOD_ALT) != 0,
                   .meta = (mod & SDL_KMOD_GUI) != 0};
}

MouseButton buttonOf(std::uint8_t button)
{
  switch (button) {
    case SDL_BUTTON_LEFT:
      return MouseButton::left;
    case SDL_BUTTON_MIDDLE:
      return MouseButton::middle;
    case SDL_BUTTON_RIGHT:
      return MouseButton::right;
    case SDL_BUTTON_X1:
      return MouseButton::extra1;
    case SDL_BUTTON_X2:
      return MouseButton::extra2;
    default:
      return MouseButton::unknown;
  }
}

template <typename Payload>
std::optional<Event> windowOnly(PlatformState& state, SDL_WindowID sdlId)
{
  const auto window = detail::windowIdOf(state, sdlId);
  if (!window) {
    return std::nullopt;
  }
  return Payload{.window = *window};
}

template <typename Payload>
std::optional<Event> windowWithMetrics(PlatformState& state, SDL_WindowID sdlId)
{
  const auto window = detail::windowIdOf(state, sdlId);
  if (!window) {
    return std::nullopt;
  }
  const auto metrics = detail::metricsOf(state, *window);
  if (!metrics) {
    return std::nullopt;
  }
  return Payload{.window = *window, .metrics = *metrics};
}

std::optional<Event> translate(PlatformState& state, const SDL_Event& event)
{
  if (event.type == state.wakeType) {
    return WakeRequested{};
  }
  switch (event.type) {
    case SDL_EVENT_QUIT:
      return QuitRequested{};
    case SDL_EVENT_WINDOW_SHOWN:
      return windowOnly<WindowShown>(state, event.window.windowID);
    case SDL_EVENT_WINDOW_EXPOSED:
      return windowOnly<WindowExposed>(state, event.window.windowID);
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
      return windowOnly<WindowCloseRequested>(state, event.window.windowID);
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
      return windowWithMetrics<WindowResized>(state, event.window.windowID);
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
      return windowWithMetrics<WindowScaleChanged>(state,
                                                   event.window.windowID);
    case SDL_EVENT_MOUSE_MOTION: {
      const auto window = detail::windowIdOf(state, event.motion.windowID);
      if (!window) {
        return std::nullopt;
      }
      return PointerMoved{.window = *window,
                          .x = static_cast<double>(event.motion.x),
                          .y = static_cast<double>(event.motion.y)};
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
      const auto window = detail::windowIdOf(state, event.button.windowID);
      if (!window) {
        return std::nullopt;
      }
      const auto button = buttonOf(event.button.button);
      if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        return PointerPressed{.window = *window,
                              .x = static_cast<double>(event.button.x),
                              .y = static_cast<double>(event.button.y),
                              .button = button};
      }
      return PointerReleased{.window = *window,
                             .x = static_cast<double>(event.button.x),
                             .y = static_cast<double>(event.button.y),
                             .button = button};
    }
    case SDL_EVENT_MOUSE_WHEEL: {
      const auto window = detail::windowIdOf(state, event.wheel.windowID);
      if (!window) {
        return std::nullopt;
      }
      return PointerWheel{.window = *window,
                          .x = static_cast<double>(event.wheel.mouse_x),
                          .y = static_cast<double>(event.wheel.mouse_y),
                          .deltaX = static_cast<double>(event.wheel.x),
                          .deltaY = static_cast<double>(event.wheel.y)};
    }
    case SDL_EVENT_KEY_DOWN: {
      const auto window = detail::windowIdOf(state, event.key.windowID);
      if (!window) {
        return std::nullopt;
      }
      return KeyPressed{.window = *window,
                        .key = keyOf(event.key.key),
                        .modifiers = modifiersOf(event.key.mod),
                        .repeat = event.key.repeat};
    }
    case SDL_EVENT_KEY_UP: {
      const auto window = detail::windowIdOf(state, event.key.windowID);
      if (!window) {
        return std::nullopt;
      }
      return KeyReleased{.window = *window,
                         .key = keyOf(event.key.key),
                         .modifiers = modifiersOf(event.key.mod)};
    }
    case SDL_EVENT_TEXT_INPUT: {
      const auto window = detail::windowIdOf(state, event.text.windowID);
      if (!window || event.text.text == nullptr) {
        return std::nullopt;
      }
      auto text = std::string{event.text.text};
      if (!detail::isSafeText(text)) {
        return std::nullopt;
      }
      return TextInput{.window = *window, .text = std::move(text)};
    }
    default:
      return std::nullopt;
  }
}

struct TranslationSpec
{
  PlatformState& state;
  const SDL_Event& event;
  std::vector<Event>& out;
};

void appendTranslated(TranslationSpec spec)
{
  const auto [state, event, out] = spec;
  auto translated = translate(state, event);
  if (translated) {
    out.push_back(std::move(*translated));
  }
  else {
    ++state.skippedEvents;
  }
}
}

Result<void> Platform::pollEvents(std::vector<Event>& out)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  auto& state = **active;
  auto event = SDL_Event{};
  while (SDL_PollEvent(&event)) {
    appendTranslated({.state = state, .event = event, .out = out});
  }
  return {};
}

Result<void> Platform::waitEvents(std::vector<Event>& out)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  auto& state = **active;
  auto event = SDL_Event{};
  if (!SDL_WaitEvent(&event)) {
    return fail(platform_errors::WAIT_FAILED, SDL_GetError());
  }
  appendTranslated({.state = state, .event = event, .out = out});
  while (SDL_PollEvent(&event)) {
    appendTranslated({.state = state, .event = event, .out = out});
  }
  return {};
}

Result<void> Platform::waitEvents(std::vector<Event>& out,
                                  std::chrono::milliseconds timeout)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  if (timeout < std::chrono::milliseconds::zero()) {
    return fail(platform_errors::INVALID_TIMEOUT);
  }
  auto& state = **active;
  const auto capped =
      std::min<std::chrono::milliseconds::rep>(timeout.count(),
                                               std::numeric_limits<int>::max());
  auto event = SDL_Event{};
  if (SDL_WaitEventTimeout(&event, static_cast<int>(capped))) {
    appendTranslated({.state = state, .event = event, .out = out});
  }
  while (SDL_PollEvent(&event)) {
    appendTranslated({.state = state, .event = event, .out = out});
  }
  return {};
}

Result<std::uint64_t> Platform::skippedEventCount() const
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  return (**active).skippedEvents;
}
}
