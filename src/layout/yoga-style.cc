#include "layout/yoga-style.hxx"

#include <array>
#include <limits>
#include <nacar/layout/style.hxx>
#include <optional>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>
#include <yoga/YGNodeStyle.h>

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

template <typename T, typename Apply>
void applyEdges(YGNodeRef node, const Edges<T>& edges, Apply apply)
{
  for (const auto& entry : edgeValues(edges)) {
    if (entry.value.has_value()) {
      apply(node, entry.edge, *entry.value);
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

void applyMargin(YGNodeRef node, YGEdge edge, Length length)
{
  switch (length.unit) {
    case LengthUnit::points:
      YGNodeStyleSetMargin(node, edge, length.value);
      return;
    case LengthUnit::percent:
      YGNodeStyleSetMarginPercent(node, edge, length.value);
      return;
    case LengthUnit::automatic:
      YGNodeStyleSetMarginAuto(node, edge);
      return;
  }
}

void applyPadding(YGNodeRef node, YGEdge edge, Length length)
{
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetPaddingPercent(node, edge, length.value);
  }
  else {
    YGNodeStyleSetPadding(node, edge, length.value);
  }
}

void applyInset(YGNodeRef node, YGEdge edge, Length length)
{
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

void applyBorder(YGNodeRef node, YGEdge edge, float width)
{
  YGNodeStyleSetBorder(node, edge, width);
}

void applyGapLength(YGNodeRef node, YGGutter gutter, Length length)
{
  if (length.unit == LengthUnit::percent) {
    YGNodeStyleSetGapPercent(node, gutter, length.value);
  }
  else {
    YGNodeStyleSetGap(node, gutter, length.value);
  }
}

YGDisplay yogaDisplay(Display value)
{
  switch (value) {
    case Display::flex:
      return YGDisplayFlex;
    case Display::none:
      return YGDisplayNone;
  }
  return YGDisplayFlex;
}

YGPositionType yogaPositionType(PositionType value)
{
  switch (value) {
    case PositionType::relative:
      return YGPositionTypeRelative;
    case PositionType::absolute:
      return YGPositionTypeAbsolute;
  }
  return YGPositionTypeRelative;
}

YGFlexDirection yogaFlexDirection(FlexDirection value)
{
  switch (value) {
    case FlexDirection::column:
      return YGFlexDirectionColumn;
    case FlexDirection::columnReverse:
      return YGFlexDirectionColumnReverse;
    case FlexDirection::row:
      return YGFlexDirectionRow;
    case FlexDirection::rowReverse:
      return YGFlexDirectionRowReverse;
  }
  return YGFlexDirectionColumn;
}

YGWrap yogaWrap(Wrap value)
{
  switch (value) {
    case Wrap::noWrap:
      return YGWrapNoWrap;
    case Wrap::wrap:
      return YGWrapWrap;
    case Wrap::wrapReverse:
      return YGWrapWrapReverse;
  }
  return YGWrapNoWrap;
}

YGJustify yogaJustify(Justify value)
{
  switch (value) {
    case Justify::flexStart:
      return YGJustifyFlexStart;
    case Justify::center:
      return YGJustifyCenter;
    case Justify::flexEnd:
      return YGJustifyFlexEnd;
    case Justify::spaceBetween:
      return YGJustifySpaceBetween;
    case Justify::spaceAround:
      return YGJustifySpaceAround;
    case Justify::spaceEvenly:
      return YGJustifySpaceEvenly;
  }
  return YGJustifyFlexStart;
}

YGAlign yogaAlign(Align value)
{
  switch (value) {
    case Align::automatic:
      return YGAlignAuto;
    case Align::flexStart:
      return YGAlignFlexStart;
    case Align::center:
      return YGAlignCenter;
    case Align::flexEnd:
      return YGAlignFlexEnd;
    case Align::stretch:
      return YGAlignStretch;
    case Align::baseline:
      return YGAlignBaseline;
    case Align::spaceBetween:
      return YGAlignSpaceBetween;
    case Align::spaceAround:
      return YGAlignSpaceAround;
    case Align::spaceEvenly:
      return YGAlignSpaceEvenly;
  }
  return YGAlignAuto;
}

YGOverflow yogaOverflow(Overflow value)
{
  switch (value) {
    case Overflow::visible:
      return YGOverflowVisible;
    case Overflow::hidden:
      return YGOverflowHidden;
    case Overflow::scroll:
      return YGOverflowScroll;
  }
  return YGOverflowVisible;
}
}

YGDirection yogaDirection(Direction value)
{
  switch (value) {
    case Direction::inherit:
      return YGDirectionInherit;
    case Direction::ltr:
      return YGDirectionLTR;
    case Direction::rtl:
      return YGDirectionRTL;
  }
  return YGDirectionInherit;
}

void applyStyle(YGNodeRef node, const Style& style)
{
  YGNodeStyleSetDisplay(node, yogaDisplay(style.display));
  YGNodeStyleSetPositionType(node, yogaPositionType(style.positionType));
  applyEdges(node, style.inset, applyInset);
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
  applyEdges(node, style.margin, applyMargin);
  applyEdges(node, style.padding, applyPadding);
  applyEdges(node, style.border, applyBorder);
  applyGapLength(node, YGGutterRow, style.gap.row);
  applyGapLength(node, YGGutterColumn, style.gap.column);
  YGNodeStyleSetOverflow(node, yogaOverflow(style.overflow));
  YGNodeStyleSetDirection(node, yogaDirection(style.direction));
}
}
