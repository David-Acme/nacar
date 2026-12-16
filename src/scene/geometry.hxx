#pragma once

#include <algorithm>
#include <nacar/layout/layout-tree.hxx>
#include <optional>

namespace nacar::scene
{
struct Point
{
  float x = 0.0F;
  float y = 0.0F;
};

inline constexpr Frame EMPTY_FRAME{};

inline bool isEmpty(const Frame& frame)
{
  return !(frame.width > 0.0F) || !(frame.height > 0.0F);
}

inline Frame intersect(const Frame& first, const Frame& second)
{
  const auto left = std::max(first.x, second.x);
  const auto top = std::max(first.y, second.y);
  const auto right = std::min(first.x + first.width, second.x + second.width);
  const auto bottom =
      std::min(first.y + first.height, second.y + second.height);
  const auto common =
      Frame{.x = left, .y = top, .width = right - left, .height = bottom - top};
  return isEmpty(common) ? EMPTY_FRAME : common;
}

inline Frame unite(const Frame& first, const Frame& second)
{
  const auto left = std::min(first.x, second.x);
  const auto top = std::min(first.y, second.y);
  const auto right = std::max(first.x + first.width, second.x + second.width);
  const auto bottom =
      std::max(first.y + first.height, second.y + second.height);
  return Frame{.x = left,
               .y = top,
               .width = right - left,
               .height = bottom - top};
}

inline bool sameFrame(const Frame& first, const Frame& second)
{
  return first.x == second.x && first.y == second.y &&
         first.width == second.width && first.height == second.height;
}

inline bool overlaps(const Frame& first, const Frame& second)
{
  return !isEmpty(intersect(first, second));
}

inline Frame clipped(const Frame& bounds, const std::optional<Frame>& clip)
{
  if (clip.has_value()) {
    return intersect(*clip, bounds);
  }
  return isEmpty(bounds) ? EMPTY_FRAME : bounds;
}

struct Presentation
{
  bool shown = false;
  Frame bounds{};
  std::optional<Frame> clip = std::nullopt;
};

inline Frame paintedArea(const Presentation& presentation)
{
  return presentation.shown ? clipped(presentation.bounds, presentation.clip)
                            : EMPTY_FRAME;
}

inline bool contains(const Frame& frame, Point point)
{
  return !isEmpty(frame) && point.x >= frame.x &&
         point.x < frame.x + frame.width && point.y >= frame.y &&
         point.y < frame.y + frame.height;
}
}
