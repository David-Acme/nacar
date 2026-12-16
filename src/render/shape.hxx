#pragma once

#include "render/display-list.hxx"

namespace nacar::render
{
struct PreparedRect
{
  double centerX = 0;
  double centerY = 0;
  double halfWidth = 0;
  double halfHeight = 0;
  double topLeft = 0;
  double topRight = 0;
  double bottomRight = 0;
  double bottomLeft = 0;
  bool degenerate = false;
};

PreparedRect prepare(const RoundedRect& shape);
double coverageAt(const PreparedRect& shape, Point point);
double roundedRectCoverage(const RoundedRect& shape, Point point);
RoundedRect insetRoundedRect(const RoundedRect& shape, float inset);
RoundedRect fitRadii(const RoundedRect& shape);
}
