#pragma once

#include <string_view>
#include <vector>

namespace nacar::test_support
{
struct BenchMetric
{
  std::string_view name;
  double value = 0.0;
  std::string_view unit;
};

bool writeBenchMetrics(const std::vector<BenchMetric>& metrics);
}
