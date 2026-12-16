#include "gates/budget-math.hxx"

#include "gates/gate-errors.hxx"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto PERCENT = 100.0;
constexpr auto METRIC_FIELDS = std::size_t{3};

std::optional<MetricLine> parseLine(std::string_view line)
{
  const auto fields = splitFields(line, ' ');
  if (fields.size() != METRIC_FIELDS || fields[0].empty() ||
      fields[2].empty()) {
    return std::nullopt;
  }
  auto value = 0.0;
  const auto* last = fields[1].data() + fields[1].size();
  const auto parsed = std::from_chars(fields[1].data(), last, value);
  if (parsed.ec != std::errc{} || parsed.ptr != last || !std::isfinite(value) ||
      value < 0.0) {
    return std::nullopt;
  }
  return MetricLine{.name = std::string{fields[0]},
                    .value = value,
                    .unit = std::string{fields[2]}};
}
}

double medianOf(std::vector<double> values)
{
  if (values.empty()) {
    return 0.0;
  }
  std::ranges::sort(values);
  const auto middle = values.size() / 2U;
  if (values.size() % 2U == 1U) {
    return values[middle];
  }
  return (values[middle - 1U] + values[middle]) / 2.0;
}

double limitOf(double budget, double marginPercent)
{
  return budget * (PERCENT + marginPercent) / PERCENT;
}

bool withinLimit(double value, double limit)
{
  return value <= limit;
}

std::vector<std::string_view> splitFields(std::string_view text, char separator)
{
  auto fields = std::vector<std::string_view>{};
  while (true) {
    const auto end = text.find(separator);
    fields.push_back(text.substr(0, end));
    if (end == std::string_view::npos) {
      return fields;
    }
    text.remove_prefix(end + 1U);
  }
}

Result<std::vector<MetricLine>> parseMetricLines(std::string_view text)
{
  auto metrics = std::vector<MetricLine>{};
  for (const auto line : splitFields(text, '\n')) {
    if (line.empty()) {
      continue;
    }
    const auto metric = parseLine(line);
    if (!metric) {
      return fail(gate_errors::MALFORMED_METRIC, std::string{line});
    }
    metrics.push_back(*metric);
  }
  return metrics;
}
}
