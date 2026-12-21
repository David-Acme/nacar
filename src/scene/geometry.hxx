#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <nacar/layout/layout-tree.hxx>
#include <optional>

namespace nacar::scene
{
struct Point
{
  float x = 0.0F;
  float y = 0.0F;
};

struct Edges
{
  float left = 0.0F;
  float top = 0.0F;
  float right = 0.0F;
  float bottom = 0.0F;

  friend bool operator==(const Edges&, const Edges&) = default;
};

inline constexpr auto INFINITE_EXTENT = std::numeric_limits<float>::infinity();
inline constexpr Edges EMPTY_EDGES{.left = INFINITE_EXTENT,
                                   .top = INFINITE_EXTENT,
                                   .right = -INFINITE_EXTENT,
                                   .bottom = -INFINITE_EXTENT};
inline constexpr Edges UNBOUNDED_EDGES{.left = -INFINITE_EXTENT,
                                       .top = -INFINITE_EXTENT,
                                       .right = INFINITE_EXTENT,
                                       .bottom = INFINITE_EXTENT};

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
  std::optional<Frame> ink = std::nullopt;
};

inline Frame paintedArea(const Presentation& presentation)
{
  if (!presentation.shown) {
    return EMPTY_FRAME;
  }
  if (!presentation.ink.has_value()) {
    return clipped(presentation.bounds, presentation.clip);
  }
  const auto& local = *presentation.ink;
  const auto painted = Frame{
      .x = std::floor(presentation.bounds.x) + local.x,
      .y = std::floor(presentation.bounds.y) + local.y,
      .width = local.width,
      .height = local.height,
  };
  return clipped(painted, presentation.clip);
}

inline bool contains(const Frame& frame, Point point)
{
  return !isEmpty(frame) && point.x >= frame.x &&
         point.x < frame.x + frame.width && point.y >= frame.y &&
         point.y < frame.y + frame.height;
}

inline Edges edgesOf(const Frame& frame)
{
  if (isEmpty(frame)) {
    return EMPTY_EDGES;
  }
  const auto edges = Edges{.left = frame.x,
                           .top = frame.y,
                           .right = frame.x + frame.width,
                           .bottom = frame.y + frame.height};
  if (!(edges.left < edges.right) || !(edges.top < edges.bottom)) {
    return EMPTY_EDGES;
  }
  return edges;
}

inline Edges unite(const Edges& first, const Edges& second)
{
  return Edges{.left = std::min(first.left, second.left),
               .top = std::min(first.top, second.top),
               .right = std::max(first.right, second.right),
               .bottom = std::max(first.bottom, second.bottom)};
}

inline Edges intersect(const Edges& first, const Edges& second)
{
  const auto common = Edges{.left = std::max(first.left, second.left),
                            .top = std::max(first.top, second.top),
                            .right = std::min(first.right, second.right),
                            .bottom = std::min(first.bottom, second.bottom)};
  if (!(common.left < common.right) || !(common.top < common.bottom)) {
    return EMPTY_EDGES;
  }
  return common;
}

inline bool contains(const Edges& edges, Point point)
{
  return point.x >= edges.left && point.x < edges.right &&
         point.y >= edges.top && point.y < edges.bottom;
}
}
