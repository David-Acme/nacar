#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace nacar::render
{
struct Color
{
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
  std::uint8_t alpha = 0;
};

struct Point
{
  float x = 0;
  float y = 0;
};

inline Point pixelCentre(std::int64_t x, std::int64_t y)
{
  return Point{
      .x = static_cast<float>(x) + 0.5F,
      .y = static_cast<float>(y) + 0.5F,
  };
}

struct Box
{
  float x = 0;
  float y = 0;
  float width = 0;
  float height = 0;
};

struct Radii
{
  float topLeft = 0;
  float topRight = 0;
  float bottomRight = 0;
  float bottomLeft = 0;
};

struct RoundedRect
{
  Box box;
  Radii radii;
};

enum class GradientKind : std::uint8_t
{
  linear,
  radial,
  conic,
};

struct GradientStop
{
  float offset = 0;
  Color color;
};

struct Gradient
{
  GradientKind kind = GradientKind::linear;
  Point start;
  Point end;
  float radius = 0;
  float startTurn = 0;
  std::uint32_t firstStop = 0;
  std::uint32_t stopCount = 0;
};

struct Fill
{
  Color color;
  std::optional<Gradient> gradient;
};

struct RectRecord
{
  RoundedRect shape;
  Fill fill;
  float borderWidth = 0;
  Color borderColor;
  RoundedRect clip;
};

struct ShadowRecord
{
  Box box;
  float radius = 0;
  Point offset;
  float blur = 0;
  float spread = 0;
  Color color;
  RoundedRect clip;
};

struct MaskRecord
{
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::size_t stride = 0;
  std::span<const std::uint8_t> alpha;
  Color color;
  RoundedRect clip;
};

enum class PrimitiveKind : std::uint8_t
{
  rect,
  shadow,
  mask,
};

struct PrimitiveRef
{
  PrimitiveKind kind = PrimitiveKind::rect;
  std::uint32_t index = 0;
};

struct DisplayList
{
  std::vector<PrimitiveRef> order;
  std::vector<RectRecord> rects;
  std::vector<ShadowRecord> shadows;
  std::vector<MaskRecord> masks;
  std::vector<GradientStop> stops;
};
}
