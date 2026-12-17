#pragma once

#include "measure/measure-platform.hxx"

namespace nacar::measure
{
Result<ExitInfo> reapChild(const ChildHandles& child);
char** inheritedEnvironment();
}
