#pragma once

#include "text/font-face.hxx"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace nacar::text
{
enum class ParagraphDirection : std::uint8_t
{
  automatic,
  ltr,
  rtl
};

enum class ParagraphAlignment : std::uint8_t
{
  start,
  end,
  center
};

struct ParagraphParams
{
  FontFace& face;
  double sizePx;
  std::string_view text;
  double widthPx;
  ParagraphDirection direction;
  ParagraphAlignment alignment;
};

struct ParagraphLine
{
  std::uint32_t textBegin;
  std::uint32_t textEnd;
  std::uint32_t glyphBegin;
  std::uint32_t glyphEnd;
  std::int32_t origin;
  std::int32_t contentWidth;
  std::int32_t top;
};

struct PlacedGlyph
{
  std::uint32_t glyphId;
  std::uint32_t cluster;
  std::int32_t x;
  std::int32_t y;
  std::int32_t advance;
};

struct GraphemeCell
{
  std::uint32_t textBegin;
  std::uint32_t line;
  std::int32_t left;
  std::int32_t right;
  bool rightToLeft;
};

struct LayoutRect
{
  std::int32_t left;
  std::int32_t top;
  std::int32_t right;
  std::int32_t bottom;
};

struct LayoutPoint
{
  std::int32_t x;
  std::int32_t y;
};

struct SelectionRange
{
  std::size_t begin;
  std::size_t end;
};

struct Caret
{
  std::int32_t x;
  std::int32_t top;
  std::int32_t height;
  std::uint32_t line;
};

inline constexpr std::int32_t POSITION_UNITS_PER_PIXEL = 64;
inline constexpr double MAX_LAYOUT_WIDTH_PX = 1048576.0;
}
