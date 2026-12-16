#pragma once

#include "render/display-list.hxx"

namespace nacar::render
{
double roundedRectCoverage(const RoundedRect& shape, Point point);
RoundedRect insetRoundedRect(const RoundedRect& shape, float inset);
}
