#include "platform-move.hxx"
#include "platform/events.hxx"
#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace
{
using nacar::platform::Event;
using nacar::platform::Key;
using nacar::platform::KeyPressed;
using nacar::platform::KeyReleased;
using nacar::platform::Modifiers;
using nacar::platform::MouseButton;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::PointerMoved;
using nacar::platform::PointerPressed;
using nacar::platform::PointerReleased;
using nacar::platform::PointerWheel;
using nacar::platform::QuitRequested;
using nacar::platform::TextInput;
using nacar::platform::WindowCloseRequested;
using nacar::platform::WindowDesc;
using nacar::platform::WindowId;
using nacar::platform::WindowResized;
using nacar::platform::WindowScaleChanged;
using nacar::platform::WindowShown;
namespace platform_errors = nacar::platform_errors;
using nacar::platform::test::moveOutOf;

struct KeyCase
{
  SDL_Keycode sdlKey;
  Key nacarKey;
};

constexpr auto KEY_CASES = std::to_array<KeyCase>({
    {.sdlKey = SDLK_A, .nacarKey = Key::a},
    {.sdlKey = SDLK_B, .nacarKey = Key::b},
    {.sdlKey = SDLK_C, .nacarKey = Key::c},
    {.sdlKey = SDLK_D, .nacarKey = Key::d},
    {.sdlKey = SDLK_E, .nacarKey = Key::e},
    {.sdlKey = SDLK_F, .nacarKey = Key::f},
    {.sdlKey = SDLK_G, .nacarKey = Key::g},
    {.sdlKey = SDLK_H, .nacarKey = Key::h},
    {.sdlKey = SDLK_I, .nacarKey = Key::i},
    {.sdlKey = SDLK_J, .nacarKey = Key::j},
    {.sdlKey = SDLK_K, .nacarKey = Key::k},
    {.sdlKey = SDLK_L, .nacarKey = Key::l},
    {.sdlKey = SDLK_M, .nacarKey = Key::m},
    {.sdlKey = SDLK_N, .nacarKey = Key::n},
    {.sdlKey = SDLK_O, .nacarKey = Key::o},
    {.sdlKey = SDLK_P, .nacarKey = Key::p},
    {.sdlKey = SDLK_Q, .nacarKey = Key::q},
    {.sdlKey = SDLK_R, .nacarKey = Key::r},
    {.sdlKey = SDLK_S, .nacarKey = Key::s},
    {.sdlKey = SDLK_T, .nacarKey = Key::t},
    {.sdlKey = SDLK_U, .nacarKey = Key::u},
    {.sdlKey = SDLK_V, .nacarKey = Key::v},
    {.sdlKey = SDLK_W, .nacarKey = Key::w},
    {.sdlKey = SDLK_X, .nacarKey = Key::x},
    {.sdlKey = SDLK_Y, .nacarKey = Key::y},
    {.sdlKey = SDLK_Z, .nacarKey = Key::z},
    {.sdlKey = SDLK_0, .nacarKey = Key::digit0},
    {.sdlKey = SDLK_1, .nacarKey = Key::digit1},
    {.sdlKey = SDLK_2, .nacarKey = Key::digit2},
    {.sdlKey = SDLK_3, .nacarKey = Key::digit3},
    {.sdlKey = SDLK_4, .nacarKey = Key::digit4},
    {.sdlKey = SDLK_5, .nacarKey = Key::digit5},
    {.sdlKey = SDLK_6, .nacarKey = Key::digit6},
    {.sdlKey = SDLK_7, .nacarKey = Key::digit7},
    {.sdlKey = SDLK_8, .nacarKey = Key::digit8},
    {.sdlKey = SDLK_9, .nacarKey = Key::digit9},
    {.sdlKey = SDLK_RETURN, .nacarKey = Key::enter},
    {.sdlKey = SDLK_ESCAPE, .nacarKey = Key::escape},
    {.sdlKey = SDLK_BACKSPACE, .nacarKey = Key::backspace},
    {.sdlKey = SDLK_DELETE, .nacarKey = Key::deleteKey},
    {.sdlKey = SDLK_TAB, .nacarKey = Key::tab},
    {.sdlKey = SDLK_SPACE, .nacarKey = Key::space},
    {.sdlKey = SDLK_LEFT, .nacarKey = Key::left},
    {.sdlKey = SDLK_RIGHT, .nacarKey = Key::right},
    {.sdlKey = SDLK_UP, .nacarKey = Key::up},
    {.sdlKey = SDLK_DOWN, .nacarKey = Key::down},
    {.sdlKey = SDLK_HOME, .nacarKey = Key::home},
    {.sdlKey = SDLK_END, .nacarKey = Key::end},
    {.sdlKey = SDLK_PAGEUP, .nacarKey = Key::pageUp},
    {.sdlKey = SDLK_PAGEDOWN, .nacarKey = Key::pageDown},
    {.sdlKey = SDLK_INSERT, .nacarKey = Key::insert},
    {.sdlKey = SDLK_LSHIFT, .nacarKey = Key::shift},
    {.sdlKey = SDLK_RSHIFT, .nacarKey = Key::shift},
    {.sdlKey = SDLK_LCTRL, .nacarKey = Key::control},
    {.sdlKey = SDLK_RCTRL, .nacarKey = Key::control},
    {.sdlKey = SDLK_LALT, .nacarKey = Key::alt},
    {.sdlKey = SDLK_RALT, .nacarKey = Key::alt},
    {.sdlKey = SDLK_LGUI, .nacarKey = Key::meta},
    {.sdlKey = SDLK_RGUI, .nacarKey = Key::meta},
});

Platform startOffscreen()
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE(started.has_value());
  return std::move(started.value());
}

WindowId openWindow(Platform& platform)
{
  auto id = platform.createWindow(WindowDesc{.title = "events",
                                             .width = 320,
                                             .height = 240,
                                             .resizable = true,
                                             .hidden = true});
  REQUIRE(id.has_value());
  return id.value();
}

SDL_Window* onlyWindow()
{
  auto count = 0;
  auto* windows = SDL_GetWindows(&count);
  REQUIRE(count == 1);
  auto* window = windows[0];
  SDL_free(static_cast<void*>(windows));
  return window;
}

SDL_WindowID sdlIdOf(SDL_Window* window)
{
  return SDL_GetWindowID(window);
}

std::vector<Event> drain(Platform& platform)
{
  auto events = std::vector<Event>{};
  REQUIRE(platform.pollEvents(events).has_value());
  return events;
}

void push(SDL_Event& event)
{
  REQUIRE(SDL_PushEvent(&event));
}

struct PointerMotion
{
  SDL_WindowID window;
  float x;
  float y;
};

void pushPointerMotion(PointerMotion motion)
{
  auto event = SDL_Event{};
  event.motion.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.windowID = motion.window;
  event.motion.x = motion.x;
  event.motion.y = motion.y;
  push(event);
}

struct PointerButton
{
  SDL_WindowID window;
  SDL_EventType type;
  std::uint8_t button;
};

void pushButton(PointerButton press)
{
  auto event = SDL_Event{};
  event.button.type = press.type;
  event.button.windowID = press.window;
  event.button.button = press.button;
  event.button.x = 5.5F;
  event.button.y = 6.25F;
  push(event);
}

struct KeyPress
{
  SDL_WindowID window;
  SDL_EventType type;
  SDL_Keycode key;
  SDL_Keymod mod;
  bool repeat;
};

void pushKey(KeyPress press)
{
  auto event = SDL_Event{};
  event.key.type = press.type;
  event.key.windowID = press.window;
  event.key.key = press.key;
  event.key.mod = press.mod;
  event.key.repeat = press.repeat;
  event.key.down = press.type == SDL_EVENT_KEY_DOWN;
  push(event);
}

Modifiers modifiersOfMask(SDL_Keymod mod)
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);
  pushKey({.window = sdlIdOf(onlyWindow()),
           .type = SDL_EVENT_KEY_DOWN,
           .key = SDLK_A,
           .mod = mod,
           .repeat = false});
  const auto events = drain(platform);
  REQUIRE(events.size() == 1);
  const auto* pressed = std::get_if<KeyPressed>(&events[0]);
  REQUIRE(pressed != nullptr);
  CHECK(pressed->window == window);
  return pressed->modifiers;
}
}

TEST_CASE("a pointer move is translated in logical coordinates")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);

  pushPointerMotion({.window = sdlIdOf(onlyWindow()), .x = 12.5F, .y = 7.25F});
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<PointerMoved>(events[0]) ==
        PointerMoved{.window = window, .x = 12.5, .y = 7.25});
}

TEST_CASE(
    "each mouse button is translated to its nacar button on press and release")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  const auto sdlWindow = sdlIdOf(onlyWindow());
  drain(platform);
  const auto buttons = std::vector<std::pair<std::uint8_t, MouseButton>>{
      {SDL_BUTTON_LEFT, MouseButton::left},
      {SDL_BUTTON_MIDDLE, MouseButton::middle},
      {SDL_BUTTON_RIGHT, MouseButton::right},
      {SDL_BUTTON_X1, MouseButton::extra1},
      {SDL_BUTTON_X2, MouseButton::extra2},
      {9, MouseButton::unknown},
  };

  for (const auto& [sdlButton, nacarButton] : buttons) {
    pushButton({.window = sdlWindow,
                .type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                .button = sdlButton});
    pushButton({.window = sdlWindow,
                .type = SDL_EVENT_MOUSE_BUTTON_UP,
                .button = sdlButton});
    const auto events = drain(platform);

    REQUIRE(events.size() == 2);
    CHECK(std::get<PointerPressed>(events[0]) ==
          PointerPressed{.window = window,
                         .x = 5.5,
                         .y = 6.25,
                         .button = nacarButton});
    CHECK(std::get<PointerReleased>(events[1]) ==
          PointerReleased{.window = window,
                          .x = 5.5,
                          .y = 6.25,
                          .button = nacarButton});
  }
}

TEST_CASE("a wheel event carries its position and both deltas")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);

  auto event = SDL_Event{};
  event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
  event.wheel.windowID = sdlIdOf(onlyWindow());
  event.wheel.x = 1.5F;
  event.wheel.y = -2.0F;
  event.wheel.mouse_x = 30.0F;
  event.wheel.mouse_y = 40.0F;
  push(event);
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<PointerWheel>(events[0]) == PointerWheel{.window = window,
                                                          .x = 30,
                                                          .y = 40,
                                                          .deltaX = 1.5,
                                                          .deltaY = -2});
}

TEST_CASE("every mapped key is translated on press and on release")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  const auto sdlWindow = sdlIdOf(onlyWindow());
  drain(platform);

  for (const auto& keyCase : KEY_CASES) {
    pushKey({.window = sdlWindow,
             .type = SDL_EVENT_KEY_DOWN,
             .key = keyCase.sdlKey,
             .mod = SDL_KMOD_NONE,
             .repeat = false});
    pushKey({.window = sdlWindow,
             .type = SDL_EVENT_KEY_UP,
             .key = keyCase.sdlKey,
             .mod = SDL_KMOD_NONE,
             .repeat = false});
    const auto events = drain(platform);

    REQUIRE(events.size() == 2);
    CHECK(std::get<KeyPressed>(events[0]).key == keyCase.nacarKey);
    CHECK(std::get<KeyReleased>(events[1]).key == keyCase.nacarKey);
    CHECK(std::get<KeyPressed>(events[0]).window == window);
  }
}

TEST_CASE("a key without a nacar name is translated as the unknown key")
{
  auto platform = startOffscreen();
  openWindow(platform);
  const auto sdlWindow = sdlIdOf(onlyWindow());
  drain(platform);

  pushKey({.window = sdlWindow,
           .type = SDL_EVENT_KEY_DOWN,
           .key = SDLK_F1,
           .mod = SDL_KMOD_NONE,
           .repeat = false});
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<KeyPressed>(events[0]).key == Key::unknown);
}

TEST_CASE("each modifier flag is translated alone, left and right alike")
{
  CHECK(modifiersOfMask(SDL_KMOD_LSHIFT) == Modifiers{.shift = true});
  CHECK(modifiersOfMask(SDL_KMOD_RSHIFT) == Modifiers{.shift = true});
  CHECK(modifiersOfMask(SDL_KMOD_LCTRL) == Modifiers{.control = true});
  CHECK(modifiersOfMask(SDL_KMOD_RCTRL) == Modifiers{.control = true});
  CHECK(modifiersOfMask(SDL_KMOD_LALT) == Modifiers{.alt = true});
  CHECK(modifiersOfMask(SDL_KMOD_RALT) == Modifiers{.alt = true});
  CHECK(modifiersOfMask(SDL_KMOD_LGUI) == Modifiers{.meta = true});
  CHECK(modifiersOfMask(SDL_KMOD_RGUI) == Modifiers{.meta = true});
  CHECK(modifiersOfMask(SDL_KMOD_NONE) == Modifiers{});
}

TEST_CASE("several modifiers at once are all reported")
{
  const auto mask = static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_RALT);

  CHECK(modifiersOfMask(mask) == Modifiers{.control = true, .alt = true});
}

TEST_CASE("a key repeat is reported as a repeat")
{
  auto platform = startOffscreen();
  openWindow(platform);
  const auto sdlWindow = sdlIdOf(onlyWindow());
  drain(platform);

  pushKey({.window = sdlWindow,
           .type = SDL_EVENT_KEY_DOWN,
           .key = SDLK_A,
           .mod = SDL_KMOD_NONE,
           .repeat = true});
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<KeyPressed>(events[0]).repeat);
}

TEST_CASE("text input is translated as the same UTF-8 bytes")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);
  static const auto text =
      std::string{"\xC3\xA9 \xE6\x97\xA5 \xF0\x9F\x98\x80"};

  auto event = SDL_Event{};
  event.text.type = SDL_EVENT_TEXT_INPUT;
  event.text.windowID = sdlIdOf(onlyWindow());
  event.text.text = text.c_str();
  push(event);
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<TextInput>(events[0]) ==
        TextInput{.window = window, .text = text});
}

TEST_CASE("text input that is null or not UTF-8 is skipped and counted")
{
  auto platform = startOffscreen();
  openWindow(platform);
  drain(platform);
  const auto before = platform.skippedEventCount().value();
  auto event = SDL_Event{};
  event.text.type = SDL_EVENT_TEXT_INPUT;
  event.text.windowID = sdlIdOf(onlyWindow());

  SECTION("a null text pointer")
  {
    event.text.text = nullptr;
  }
  SECTION("an invalid UTF-8 continuation byte")
  {
    event.text.text = "\xC3\x28";
  }
  SECTION("an encoded UTF-16 surrogate")
  {
    event.text.text = "\xED\xA0\x80";
  }
  push(event);
  const auto events = drain(platform);

  CHECK(events.empty());
  CHECK(platform.skippedEventCount().value() == before + 1);
}

TEST_CASE("quit and window close requests are translated")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);

  auto quit = SDL_Event{};
  quit.type = SDL_EVENT_QUIT;
  push(quit);
  auto close = SDL_Event{};
  close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
  close.window.windowID = sdlIdOf(onlyWindow());
  push(close);
  const auto events = drain(platform);

  REQUIRE(events.size() == 2);
  CHECK(std::get<QuitRequested>(events[0]) == QuitRequested{});
  CHECK(std::get<WindowCloseRequested>(events[1]) ==
        WindowCloseRequested{.window = window});
}

TEST_CASE("a window shown event is translated to the window")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);

  auto shown = SDL_Event{};
  shown.window.type = SDL_EVENT_WINDOW_SHOWN;
  shown.window.windowID = sdlIdOf(onlyWindow());
  push(shown);
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<WindowShown>(events[0]) == WindowShown{.window = window});
}

TEST_CASE("showing a hidden window makes SDL report it as shown")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);

  SDL_ShowWindow(onlyWindow());
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  CHECK(std::get<WindowShown>(events[0]) == WindowShown{.window = window});
}

TEST_CASE("a resize reports the new logical and pixel size")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);
  SDL_SetWindowSize(onlyWindow(), 300, 200);

  auto resized = SDL_Event{};
  resized.window.type = SDL_EVENT_WINDOW_RESIZED;
  resized.window.windowID = sdlIdOf(onlyWindow());
  resized.window.data1 = 300;
  resized.window.data2 = 200;
  push(resized);
  const auto events = drain(platform);

  auto found = false;
  for (const auto& event : events) {
    const auto* change = std::get_if<WindowResized>(&event);
    if (change != nullptr && change->window == window) {
      CHECK(change->metrics.width == 300);
      CHECK(change->metrics.height == 200);
      CHECK(change->metrics.pixelWidth == 300);
      CHECK(change->metrics.pixelHeight == 200);
      found = true;
    }
  }
  CHECK(found);
}

TEST_CASE("a display scale change reports the scale SDL reports")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  drain(platform);

  auto changed = SDL_Event{};
  changed.window.type = SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED;
  changed.window.windowID = sdlIdOf(onlyWindow());
  push(changed);
  const auto events = drain(platform);

  REQUIRE(events.size() == 1);
  const auto& change = std::get<WindowScaleChanged>(events[0]);
  CHECK(change.window == window);
  CHECK(change.metrics.displayScale == SDL_GetWindowDisplayScale(onlyWindow()));
}

TEST_CASE(
    "events for a window the platform does not own are skipped and counted")
{
  auto platform = startOffscreen();
  openWindow(platform);
  drain(platform);
  const auto before = platform.skippedEventCount();
  REQUIRE(before.has_value());

  pushKey({.window = 0,
           .type = SDL_EVENT_KEY_DOWN,
           .key = SDLK_A,
           .mod = SDL_KMOD_NONE,
           .repeat = false});
  const auto events = drain(platform);

  CHECK(events.empty());
  CHECK(platform.skippedEventCount().value() == before.value() + 1);
}

TEST_CASE("every input kind for a window the platform does not own is skipped")
{
  auto platform = startOffscreen();
  openWindow(platform);
  drain(platform);
  const auto before = platform.skippedEventCount().value();

  pushButton({.window = 0,
              .type = SDL_EVENT_MOUSE_BUTTON_DOWN,
              .button = SDL_BUTTON_LEFT});
  pushButton({.window = 0,
              .type = SDL_EVENT_MOUSE_BUTTON_UP,
              .button = SDL_BUTTON_LEFT});
  pushKey({.window = 0,
           .type = SDL_EVENT_KEY_UP,
           .key = SDLK_A,
           .mod = SDL_KMOD_NONE,
           .repeat = false});
  auto wheel = SDL_Event{};
  wheel.wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.windowID = 0;
  push(wheel);
  auto text = SDL_Event{};
  text.text.type = SDL_EVENT_TEXT_INPUT;
  text.text.windowID = 0;
  text.text.text = "a";
  push(text);
  auto close = SDL_Event{};
  close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
  close.window.windowID = 0;
  push(close);
  const auto events = drain(platform);

  CHECK(events.empty());
  CHECK(platform.skippedEventCount().value() == before + 6);
}

TEST_CASE("events for a destroyed window are skipped and counted")
{
  auto platform = startOffscreen();
  const auto window = openWindow(platform);
  const auto sdlWindow = sdlIdOf(onlyWindow());
  REQUIRE(platform.destroyWindow(window).has_value());
  drain(platform);
  const auto before = platform.skippedEventCount().value();

  pushPointerMotion({.window = sdlWindow, .x = 1, .y = 1});
  const auto events = drain(platform);

  CHECK(events.empty());
  CHECK(platform.skippedEventCount().value() == before + 1);
}

TEST_CASE("unknown SDL event types are skipped and counted without a crash")
{
  auto platform = startOffscreen();
  openWindow(platform);
  drain(platform);
  const auto before = platform.skippedEventCount().value();

  auto clipboard = SDL_Event{};
  clipboard.type = SDL_EVENT_CLIPBOARD_UPDATE;
  push(clipboard);
  auto user = SDL_Event{};
  user.type = SDL_EVENT_USER + 0x100;
  push(user);
  const auto events = drain(platform);

  CHECK(events.empty());
  CHECK(platform.skippedEventCount().value() == before + 2);
}

TEST_CASE("the skipped count is zero for a fresh platform")
{
  auto platform = startOffscreen();

  CHECK(platform.skippedEventCount().value() == 0);
}

TEST_CASE("polling an unstarted platform is an error")
{
  auto platform = startOffscreen();
  const auto other = moveOutOf(platform);
  auto events = std::vector<Event>{};

  const auto polled = platform.pollEvents(events);

  REQUIRE_FALSE(polled.has_value());
  CHECK(nacar::is(polled.error(), platform_errors::NOT_STARTED));
}
