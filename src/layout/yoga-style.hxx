#pragma once

#include <nacar/layout/style.hxx>
#include <yoga/YGEnums.h>
#include <yoga/YGNode.h>

namespace nacar::layout_detail
{
YGDirection yogaDirection(Direction value);
void applyStyle(YGNodeRef node, const Style& style);
}
