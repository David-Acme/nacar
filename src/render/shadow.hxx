#pragma once

#include "render/display-list.hxx"

namespace nacar::render
{
double shadowCoverage(const ShadowRecord& shadow, Point point);
}
