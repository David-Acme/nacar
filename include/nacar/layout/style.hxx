#pragma once

#include <cstdint>
#include <optional>

namespace nacar
{
enum class Display : std::uint8_t
{
  flex,
  none
};

enum class PositionType : std::uint8_t
{
  relative,
  absolute
};

enum class FlexDirection : std::uint8_t
{
  column,
  columnReverse,
  row,
  rowReverse
};

enum class Wrap : std::uint8_t
{
  noWrap,
  wrap,
  wrapReverse
};

enum class Justify : std::uint8_t
{
  flexStart,
  center,
  flexEnd,
  spaceBetween,
  spaceAround,
  spaceEvenly
};

enum class Align : std::uint8_t
{
  automatic,
  flexStart,
  center,
  flexEnd,
  stretch,
  baseline,
  spaceBetween,
  spaceAround,
  spaceEvenly
};

enum class Overflow : std::uint8_t
{
  visible,
  hidden,
  scroll
};

enum class Direction : std::uint8_t
{
  inherit,
  ltr,
  rtl
};

enum class LengthUnit : std::uint8_t
{
  points,
  percent,
  automatic
};

struct Length
{
  LengthUnit unit = LengthUnit::points;
  float value = 0.0F;
};

inline constexpr Length AUTOMATIC_LENGTH{.unit = LengthUnit::automatic};

template <typename T>
struct Edges
{
  T left{};
  T top{};
  T right{};
  T bottom{};
  std::optional<T> start{};
  std::optional<T> end{};
};

struct Gap
{
  Length row{};
  Length column{};
};

struct Style
{
  Display display = Display::flex;
  PositionType positionType = PositionType::relative;
  Edges<Length> inset{.left = AUTOMATIC_LENGTH,
                      .top = AUTOMATIC_LENGTH,
                      .right = AUTOMATIC_LENGTH,
                      .bottom = AUTOMATIC_LENGTH};
  FlexDirection flexDirection = FlexDirection::column;
  Wrap wrap = Wrap::noWrap;
  Justify justifyContent = Justify::flexStart;
  Align alignItems = Align::stretch;
  Align alignSelf = Align::automatic;
  Align alignContent = Align::flexStart;
  float flexGrow = 0.0F;
  float flexShrink = 0.0F;
  Length flexBasis = AUTOMATIC_LENGTH;
  Length width = AUTOMATIC_LENGTH;
  Length height = AUTOMATIC_LENGTH;
  Length minWidth = AUTOMATIC_LENGTH;
  Length minHeight = AUTOMATIC_LENGTH;
  Length maxWidth = AUTOMATIC_LENGTH;
  Length maxHeight = AUTOMATIC_LENGTH;
  std::optional<float> aspectRatio = std::nullopt;
  Edges<Length> margin{};
  Edges<Length> padding{};
  Edges<float> border{};
  Gap gap{};
  Overflow overflow = Overflow::visible;
  Direction direction = Direction::inherit;
};
}
