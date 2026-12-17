#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
struct MetricLine
{
  std::string name;
  double value = 0.0;
  std::string unit;
};

double medianOf(std::vector<double> values);
double limitOf(double budget, double marginPercent);
bool withinLimit(double value, double limit);
std::vector<std::string_view> splitFields(std::string_view text,
                                          char separator);
Result<std::vector<MetricLine>> parseMetricLines(std::string_view text);
Result<std::uint64_t> parseCachegrindSummary(std::string_view text);
Result<double> mannWhitneyPValue(const std::vector<double>& first,
                                 const std::vector<double>& second);
}
