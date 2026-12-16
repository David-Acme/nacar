#pragma once

#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>

namespace nacar::layout_detail
{
Result<void> checkStyle(const Style& style);
Result<void> checkOptions(const ComputeOptions& options);
}
