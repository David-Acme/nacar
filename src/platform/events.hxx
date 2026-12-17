#pragma once

#include "platform/window.hxx"

#include <cstdint>
#include <string>
#include <variant>

namespace nacar::platform
{
enum class Key : std::uint8_t
{
  unknown,
  a,
  b,
  c,
  d,
  e,
  f,
  g,
  h,
  i,
  j,
  k,
  l,
  m,
  n,
  o,
  p,
  q,
  r,
  s,
  t,
  u,
  v,
  w,
  x,
  y,
  z,
  digit0,
  digit1,
  digit2,
  digit3,
  digit4,
  digit5,
  digit6,
  digit7,
  digit8,
  digit9,
  enter,
  escape,
  backspace,
  deleteKey,
  tab,
  space,
  left,
  right,
  up,
  down,
  home,
  end,
  pageUp,
  pageDown,
  insert,
  shift,
  control,
  alt,
  meta
};

enum class MouseButton : std::uint8_t
{
  unknown,
  left,
  middle,
  right,
  extra1,
  extra2
};

struct Modifiers
{
  bool shift = false;
  bool control = false;
  bool alt = false;
  bool meta = false;

  friend bool operator==(const Modifiers&, const Modifiers&) = default;
};

struct QuitRequested
{
  friend bool operator==(const QuitRequested&, const QuitRequested&) = default;
};

struct WindowCloseRequested
{
  WindowId window;

  friend bool operator==(const WindowCloseRequested&,
                         const WindowCloseRequested&) = default;
};

struct WindowShown
{
  WindowId window;

  friend bool operator==(const WindowShown&, const WindowShown&) = default;
};

struct WindowResized
{
  WindowId window;
  WindowMetrics metrics;

  friend bool operator==(const WindowResized&, const WindowResized&) = default;
};

struct WindowScaleChanged
{
  WindowId window;
  WindowMetrics metrics;

  friend bool operator==(const WindowScaleChanged&,
                         const WindowScaleChanged&) = default;
};

struct PointerMoved
{
  WindowId window;
  double x = 0;
  double y = 0;

  friend bool operator==(const PointerMoved&, const PointerMoved&) = default;
};

struct PointerPressed
{
  WindowId window;
  double x = 0;
  double y = 0;
  MouseButton button = MouseButton::unknown;

  friend bool operator==(const PointerPressed&,
                         const PointerPressed&) = default;
};

struct PointerReleased
{
  WindowId window;
  double x = 0;
  double y = 0;
  MouseButton button = MouseButton::unknown;

  friend bool operator==(const PointerReleased&,
                         const PointerReleased&) = default;
};

struct PointerWheel
{
  WindowId window;
  double x = 0;
  double y = 0;
  double deltaX = 0;
  double deltaY = 0;

  friend bool operator==(const PointerWheel&, const PointerWheel&) = default;
};

struct KeyPressed
{
  WindowId window;
  Key key = Key::unknown;
  Modifiers modifiers;
  bool repeat = false;

  friend bool operator==(const KeyPressed&, const KeyPressed&) = default;
};

struct KeyReleased
{
  WindowId window;
  Key key = Key::unknown;
  Modifiers modifiers;

  friend bool operator==(const KeyReleased&, const KeyReleased&) = default;
};

struct TextInput
{
  WindowId window;
  std::string text;

  friend bool operator==(const TextInput&, const TextInput&) = default;
};

struct WindowExposed
{
  WindowId window;

  friend bool operator==(const WindowExposed&, const WindowExposed&) = default;
};

struct WakeRequested
{
  friend bool operator==(const WakeRequested&, const WakeRequested&) = default;
};

using Event =
    std::variant<QuitRequested, WindowCloseRequested, WindowShown,
                 WindowResized, WindowScaleChanged, WindowExposed, PointerMoved,
                 PointerPressed, PointerReleased, PointerWheel, KeyPressed,
                 KeyReleased, TextInput, WakeRequested>;
}
