#pragma once

#include <cstdint>
#include <string>

namespace nacar::platform
{
struct WindowId
{
  std::uint32_t index = 0;
  std::uint32_t generation = 0;

  friend bool operator==(const WindowId&, const WindowId&) = default;
};

struct WindowDesc
{
  std::string title;
  double width = 0;
  double height = 0;
  bool resizable = true;
  bool hidden = false;
};

struct WindowMetrics
{
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::int32_t pixelWidth = 0;
  std::int32_t pixelHeight = 0;
  float displayScale = 1;

  friend bool operator==(const WindowMetrics&, const WindowMetrics&) = default;
};
}
