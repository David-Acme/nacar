#include "layout/yoga-style.hxx"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>
#include <nacar/layout/style.hxx>
#include <optional>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>
#include <yoga/YGNodeStyle.h>
#include <yoga/YGValue.h>

namespace nacar::layout_detail
{
namespace
{
constexpr auto UNDEFINED_VALUE = std::numeric_limits<float>::quiet_NaN();

template <typename T>
struct EdgeValue
{
  YGEdge edge;
  std::optional<T> value;
};

template <typename T>
std::array<EdgeValue<T>, 6> edgeValues(const Edges<T>& edges)
{
  return {{{.edge = YGEdgeLeft, .value = edges.left},
           {.edge = YGEdgeTop, .value = edges.top},
           {.edge = YGEdgeRight, .value = edges.right},
           {.edge = YGEdgeBottom, .value = edges.bottom},
           {.edge = YGEdgeStart, .value = edges.start},
           {.edge = YGEdgeEnd, .value = edges.end}}};
}

template <typename T>
struct EdgeWrite
{
  YGNodeRef node;
  YGEdge edge;
  T value;
};

template <typename T, typename Apply>
struct EdgesSpec
{
  YGNodeRef node;
  const Edges<T>& edges;
  Apply apply;
};

template <typename T, typename Apply>
void applyEdges(EdgesSpec<T, Apply> spec)
{
  for (const auto& entry : edgeValues(spec.edges)) {
    if (entry.value.has_value()) {
      spec.apply(EdgeWrite<T>{.node = spec.node,
                              .edge = entry.edge,
                              .value = *entry.value});
    }
  }
}

void applyWidth(YGNodeRef node, Length length)
{
  switch (length.unit) {
    case LengthUnit::points:
      YGNodeStyleSetWidth(node, length.value);
      return;
    case LengthUnit::percent:
      YGNodeStyleSetWidthPercent(node, length.value);
      return;
    case LengthUnit::automatic:
      YGNodeStyleSetWidthAuto(node);
      return;
  }
}

void applyHeight(YGNodeRef node, Length length)
{
  switch (length.unit) {
    case LengthUnit::points:
      YGNodeStyleSetHeight(node, length.value);
      return;
    case LengthUnit::percent:
      YGNodeStyleSetHeightPercent(node, length.value);
      return;
    case LengthUnit::automatic:
      YGNodeStyleSetHeightAuto(node);
      return;
  }
}

void applyFlexBasis(YGNodeRef node, Length length)
{
  switch (length.unit) {
    case LengthUnit::points:
      YGNodeStyleSetFlexBasis(node, length.value);
      return;
    case LengthUnit::percent:
      YGNodeStyleSetFlexBasisPercent(node, length.value);
      return;
    case LengthUnit::automatic:
      YGNodeStyleSetFlexBasisAuto(node);
      return;
  }
}

void applyMinWidth(YGNodeRef node, Length length)
{
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetMinWidthPercent(node, length.value);
  }
  else {
    YGNodeStyleSetMinWidth(node, length.unit == LengthUnit::points
                                     ? length.value
                                     : UNDEFINED_VALUE);
  }
}

void applyMinHeight(YGNodeRef node, Length length)
{
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetMinHeightPercent(node, length.value);
  }
  else {
    YGNodeStyleSetMinHeight(node, length.unit == LengthUnit::points
                                      ? length.value
                                      : UNDEFINED_VALUE);
  }
}

void applyMaxWidth(YGNodeRef node, Length length)
{
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetMaxWidthPercent(node, length.value);
  }
  else {
    YGNodeStyleSetMaxWidth(node, length.unit == LengthUnit::points
                                     ? length.value
                                     : UNDEFINED_VALUE);
  }
}

void applyMaxHeight(YGNodeRef node, Length length)
{
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetMaxHeightPercent(node, length.value);
  }
  else {
    YGNodeStyleSetMaxHeight(node, length.unit == LengthUnit::points
                                      ? length.value
                                      : UNDEFINED_VALUE);
  }
}

void applyPadding(EdgeWrite<Length> write)
{
  const auto [node, edge, length] = write;
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetPaddingPercent(node, edge, length.value);
  }
  else {
    YGNodeStyleSetPadding(node, edge, length.value);
  }
}

void applyInset(EdgeWrite<Length> write)
{
  const auto [node, edge, length] = write;
  switch (length.unit) {
    case LengthUnit::points:
      YGNodeStyleSetPosition(node, edge, length.value);
      return;
    case LengthUnit::percent:
      YGNodeStyleSetPositionPercent(node, edge, length.value);
      return;
    case LengthUnit::automatic:
      YGNodeStyleSetPositionAuto(node, edge);
      return;
  }
}

void applyBorder(EdgeWrite<float> write)
{
  YGNodeStyleSetBorder(write.node, write.edge, write.value);
}

struct GapLengthSpec
{
  YGNodeRef node;
  YGGutter gutter;
  Length length;
};

void applyGapLength(GapLengthSpec spec)
{
  const auto [node, gutter, length] = spec;
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetGapPercent(node, gutter, length.value);
  }
  else {
    YGNodeStyleSetGap(node, gutter, length.value);
  }
}

inline constexpr auto YOGA_DISPLAYS =
    std::to_array<YGDisplay>({YGDisplayFlex, YGDisplayNone});
inline constexpr auto YOGA_POSITION_TYPES = std::to_array<YGPositionType>(
    {YGPositionTypeRelative, YGPositionTypeAbsolute});
inline constexpr auto YOGA_FLEX_DIRECTIONS = std::to_array<YGFlexDirection>(
    {YGFlexDirectionColumn, YGFlexDirectionColumnReverse, YGFlexDirectionRow,
     YGFlexDirectionRowReverse});
inline constexpr auto YOGA_WRAPS =
    std::to_array<YGWrap>({YGWrapNoWrap, YGWrapWrap, YGWrapWrapReverse});
inline constexpr auto YOGA_JUSTIFIES = std::to_array<YGJustify>(
    {YGJustifyFlexStart, YGJustifyCenter, YGJustifyFlexEnd,
     YGJustifySpaceBetween, YGJustifySpaceAround, YGJustifySpaceEvenly});
inline constexpr auto YOGA_ALIGNS = std::to_array<YGAlign>(
    {YGAlignAuto, YGAlignFlexStart, YGAlignCenter, YGAlignFlexEnd,
     YGAlignStretch, YGAlignBaseline, YGAlignSpaceBetween, YGAlignSpaceAround,
     YGAlignSpaceEvenly});
inline constexpr auto YOGA_OVERFLOWS = std::to_array<YGOverflow>(
    {YGOverflowVisible, YGOverflowHidden, YGOverflowScroll});
inline constexpr auto YOGA_DIRECTIONS = std::to_array<YGDirection>(
    {YGDirectionInherit, YGDirectionLTR, YGDirectionRTL});
inline constexpr auto LENGTH_UNITS_OF_YOGA =
    std::to_array<LengthUnit>({LengthUnit::automatic, LengthUnit::points,
                               LengthUnit::percent, LengthUnit::automatic});

static_assert(YGUnitUndefined == 0 && YGUnitPoint == 1 && YGUnitPercent == 2 &&
              YGUnitAuto == 3);

YGDisplay yogaDisplay(Display value)
{
  return YOGA_DISPLAYS.at(static_cast<std::size_t>(value));
}

YGPositionType yogaPositionType(PositionType value)
{
  return YOGA_POSITION_TYPES.at(static_cast<std::size_t>(value));
}

YGFlexDirection yogaFlexDirection(FlexDirection value)
{
  return YOGA_FLEX_DIRECTIONS.at(static_cast<std::size_t>(value));
}

YGWrap yogaWrap(Wrap value)
{
  return YOGA_WRAPS.at(static_cast<std::size_t>(value));
}

YGJustify yogaJustify(Justify value)
{
  return YOGA_JUSTIFIES.at(static_cast<std::size_t>(value));
}

YGAlign yogaAlign(Align value)
{
  return YOGA_ALIGNS.at(static_cast<std::size_t>(value));
}

YGOverflow yogaOverflow(Overflow value)
{
  return YOGA_OVERFLOWS.at(static_cast<std::size_t>(value));
}
}

YGDirection yogaDirection(Direction value)
{
  return YOGA_DIRECTIONS.at(static_cast<std::size_t>(value));
}

void applyStyle(YGNodeRef node, const Style& style)
{
  YGNodeStyleSetDisplay(node, yogaDisplay(style.display));
  YGNodeStyleSetPositionType(node, yogaPositionType(style.positionType));
  applyEdges(
      EdgesSpec{.node = node, .edges = style.inset, .apply = applyInset});
  YGNodeStyleSetFlexDirection(node, yogaFlexDirection(style.flexDirection));
  YGNodeStyleSetFlexWrap(node, yogaWrap(style.wrap));
  YGNodeStyleSetJustifyContent(node, yogaJustify(style.justifyContent));
  YGNodeStyleSetAlignItems(node, yogaAlign(style.alignItems));
  YGNodeStyleSetAlignSelf(node, yogaAlign(style.alignSelf));
  YGNodeStyleSetAlignContent(node, yogaAlign(style.alignContent));
  YGNodeStyleSetFlexGrow(node, style.flexGrow);
  YGNodeStyleSetFlexShrink(node, style.flexShrink);
  applyFlexBasis(node, style.flexBasis);
  applyWidth(node, style.width);
  applyHeight(node, style.height);
  applyMinWidth(node, style.minWidth);
  applyMinHeight(node, style.minHeight);
  applyMaxWidth(node, style.maxWidth);
  applyMaxHeight(node, style.maxHeight);
  YGNodeStyleSetAspectRatio(node, style.aspectRatio.value_or(UNDEFINED_VALUE));
  applyEdges(
      EdgesSpec{.node = node, .edges = style.padding, .apply = applyPadding});
  applyEdges(
      EdgesSpec{.node = node, .edges = style.border, .apply = applyBorder});
  applyGapLength(GapLengthSpec{.node = node,
                               .gutter = YGGutterRow,
                               .length = style.gap.row});
  applyGapLength(GapLengthSpec{.node = node,
                               .gutter = YGGutterColumn,
                               .length = style.gap.column});
  YGNodeStyleSetOverflow(node, yogaOverflow(style.overflow));
  YGNodeStyleSetDirection(node, yogaDirection(style.direction));
}

GapUnits gapUnitsOf(const Style& style)
{
  return GapUnits{.row = style.gap.row.unit, .column = style.gap.column.unit};
}

namespace
{
Display displayFromYoga(YGDisplay value)
{
  switch (value) {
    case YGDisplayFlex:
      return Display::flex;
    case YGDisplayNone:
      return Display::none;
    case YGDisplayContents:
      break;
  }
  std::abort();
}

PositionType positionTypeFromYoga(YGPositionType value)
{
  switch (value) {
    case YGPositionTypeRelative:
      return PositionType::relative;
    case YGPositionTypeAbsolute:
      return PositionType::absolute;
    case YGPositionTypeStatic:
      break;
  }
  std::abort();
}

FlexDirection flexDirectionFromYoga(YGFlexDirection value)
{
  switch (value) {
    case YGFlexDirectionColumn:
      return FlexDirection::column;
    case YGFlexDirectionColumnReverse:
      return FlexDirection::columnReverse;
    case YGFlexDirectionRow:
      return FlexDirection::row;
    case YGFlexDirectionRowReverse:
      return FlexDirection::rowReverse;
  }
  std::abort();
}

Wrap wrapFromYoga(YGWrap value)
{
  switch (value) {
    case YGWrapNoWrap:
      return Wrap::noWrap;
    case YGWrapWrap:
      return Wrap::wrap;
    case YGWrapWrapReverse:
      return Wrap::wrapReverse;
  }
  std::abort();
}

Justify justifyFromYoga(YGJustify value)
{
  switch (value) {
    case YGJustifyFlexStart:
      return Justify::flexStart;
    case YGJustifyCenter:
      return Justify::center;
    case YGJustifyFlexEnd:
      return Justify::flexEnd;
    case YGJustifySpaceBetween:
      return Justify::spaceBetween;
    case YGJustifySpaceAround:
      return Justify::spaceAround;
    case YGJustifySpaceEvenly:
      return Justify::spaceEvenly;
  }
  std::abort();
}

Align alignFromYoga(YGAlign value)
{
  switch (value) {
    case YGAlignAuto:
      return Align::automatic;
    case YGAlignFlexStart:
      return Align::flexStart;
    case YGAlignCenter:
      return Align::center;
    case YGAlignFlexEnd:
      return Align::flexEnd;
    case YGAlignStretch:
      return Align::stretch;
    case YGAlignBaseline:
      return Align::baseline;
    case YGAlignSpaceBetween:
      return Align::spaceBetween;
    case YGAlignSpaceAround:
      return Align::spaceAround;
    case YGAlignSpaceEvenly:
      return Align::spaceEvenly;
  }
  std::abort();
}

Overflow overflowFromYoga(YGOverflow value)
{
  switch (value) {
    case YGOverflowVisible:
      return Overflow::visible;
    case YGOverflowHidden:
      return Overflow::hidden;
    case YGOverflowScroll:
      return Overflow::scroll;
  }
  std::abort();
}

Direction directionFromYoga(YGDirection value)
{
  switch (value) {
    case YGDirectionInherit:
      return Direction::inherit;
    case YGDirectionLTR:
      return Direction::ltr;
    case YGDirectionRTL:
      return Direction::rtl;
  }
  std::abort();
}

Length lengthFromYoga(YGValue value)
{
  const auto unit =
      LENGTH_UNITS_OF_YOGA.at(static_cast<std::size_t>(value.unit));
  if (unit == LengthUnit::automatic) {
    return AUTOMATIC_LENGTH;
  }
  return Length{.unit = unit, .value = value.value};
}

std::optional<Length> optionalLengthFromYoga(YGValue value)
{
  if (value.unit == YGUnitUndefined) {
    return std::nullopt;
  }
  return lengthFromYoga(value);
}

template <typename Get>
Edges<Length> lengthEdges(YGNodeConstRef node, Get get)
{
  return Edges<Length>{.left = lengthFromYoga(get(node, YGEdgeLeft)),
                       .top = lengthFromYoga(get(node, YGEdgeTop)),
                       .right = lengthFromYoga(get(node, YGEdgeRight)),
                       .bottom = lengthFromYoga(get(node, YGEdgeBottom)),
                       .start = optionalLengthFromYoga(get(node, YGEdgeStart)),
                       .end = optionalLengthFromYoga(get(node, YGEdgeEnd))};
}

std::optional<float> optionalPointsFromYoga(float value)
{
  if (std::isnan(value)) {
    return std::nullopt;
  }
  return value;
}

Edges<float> borderEdges(YGNodeConstRef node)
{
  return Edges<float>{.left = YGNodeStyleGetBorder(node, YGEdgeLeft),
                      .top = YGNodeStyleGetBorder(node, YGEdgeTop),
                      .right = YGNodeStyleGetBorder(node, YGEdgeRight),
                      .bottom = YGNodeStyleGetBorder(node, YGEdgeBottom),
                      .start = optionalPointsFromYoga(
                          YGNodeStyleGetBorder(node, YGEdgeStart)),
                      .end = optionalPointsFromYoga(
                          YGNodeStyleGetBorder(node, YGEdgeEnd))};
}
}

Style readStyle(YGNodeConstRef node, GapUnits gapUnits)
{
  return Style{
      .display = displayFromYoga(YGNodeStyleGetDisplay(node)),
      .positionType = positionTypeFromYoga(YGNodeStyleGetPositionType(node)),
      .inset = lengthEdges(node, YGNodeStyleGetPosition),
      .flexDirection = flexDirectionFromYoga(YGNodeStyleGetFlexDirection(node)),
      .wrap = wrapFromYoga(YGNodeStyleGetFlexWrap(node)),
      .justifyContent = justifyFromYoga(YGNodeStyleGetJustifyContent(node)),
      .alignItems = alignFromYoga(YGNodeStyleGetAlignItems(node)),
      .alignSelf = alignFromYoga(YGNodeStyleGetAlignSelf(node)),
      .alignContent = alignFromYoga(YGNodeStyleGetAlignContent(node)),
      .flexGrow = YGNodeStyleGetFlexGrow(node),
      .flexShrink = YGNodeStyleGetFlexShrink(node),
      .flexBasis = lengthFromYoga(YGNodeStyleGetFlexBasis(node)),
      .width = lengthFromYoga(YGNodeStyleGetWidth(node)),
      .height = lengthFromYoga(YGNodeStyleGetHeight(node)),
      .minWidth = lengthFromYoga(YGNodeStyleGetMinWidth(node)),
      .minHeight = lengthFromYoga(YGNodeStyleGetMinHeight(node)),
      .maxWidth = lengthFromYoga(YGNodeStyleGetMaxWidth(node)),
      .maxHeight = lengthFromYoga(YGNodeStyleGetMaxHeight(node)),
      .aspectRatio = optionalPointsFromYoga(YGNodeStyleGetAspectRatio(node)),
      .padding = lengthEdges(node, YGNodeStyleGetPadding),
      .border = borderEdges(node),
      .gap = Gap{.row = Length{.unit = gapUnits.row,
                               .value = YGNodeStyleGetGap(node, YGGutterRow)},
                 .column =
                     Length{.unit = gapUnits.column,
                            .value = YGNodeStyleGetGap(node, YGGutterColumn)}},
      .overflow = overflowFromYoga(YGNodeStyleGetOverflow(node)),
      .direction = directionFromYoga(YGNodeStyleGetDirection(node)),
  };
}
}
