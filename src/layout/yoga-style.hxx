#pragma once

#include <nacar/layout/style.hxx>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>

namespace nacar::layout_detail
{
struct GapUnits
{
  LengthUnit row = LengthUnit::points;
  LengthUnit column = LengthUnit::points;
};

YGDirection yogaDirection(Direction value);
void applyStyle(YGNodeRef node, const Style& style);
GapUnits gapUnitsOf(const Style& style);
Style readStyle(YGNodeConstRef node, GapUnits gapUnits);
}
