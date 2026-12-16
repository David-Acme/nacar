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
constexpr auto SUMMARY_KEY = std::string_view{"summary:"};
constexpr auto MANN_WHITNEY_MIN_RUNS = std::size_t{8};
constexpr auto HALF = 0.5;
constexpr auto TWO = 2.0;
constexpr auto TWELVE = 12.0;
constexpr auto SQRT_TWO = 1.4142135623730951;

struct RankedValue
{
  double value = 0.0;
  bool fromFirst = false;
};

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

Result<std::uint64_t> parseCachegrindSummary(std::string_view text)
{
  for (const auto line : splitFields(text, '\n')) {
    if (!line.starts_with(SUMMARY_KEY)) {
      continue;
    }
    auto digits = line.substr(SUMMARY_KEY.size());
    while (!digits.empty() && digits.front() == ' ') {
      digits.remove_prefix(1);
    }
    auto count = std::uint64_t{0};
    const auto* last = digits.data() + digits.size();
    const auto parsed = std::from_chars(digits.data(), last, count);
    if (digits.empty() || parsed.ec != std::errc{} || parsed.ptr != last) {
      return fail(gate_errors::CACHEGRIND_SUMMARY_INVALID, std::string{line});
    }
    return count;
  }
  return fail(gate_errors::CACHEGRIND_SUMMARY_INVALID,
              "no summary line in the output");
}

Result<double> mannWhitneyPValue(const std::vector<double>& first,
                                 const std::vector<double>& second)
{
  if (first.size() < MANN_WHITNEY_MIN_RUNS ||
      second.size() < MANN_WHITNEY_MIN_RUNS) {
    return fail(gate_errors::TOO_FEW_RUNS);
  }
  auto pooled = std::vector<RankedValue>{};
  pooled.reserve(first.size() + second.size());
  for (const auto value : first) {
    pooled.push_back(RankedValue{.value = value, .fromFirst = true});
  }
  for (const auto value : second) {
    pooled.push_back(RankedValue{.value = value, .fromFirst = false});
  }
  std::ranges::sort(pooled, {}, &RankedValue::value);
  const auto firstCount = static_cast<double>(first.size());
  const auto secondCount = static_cast<double>(second.size());
  const auto total = firstCount + secondCount;
  auto firstRankSum = 0.0;
  auto tieTerm = 0.0;
  auto begin = std::size_t{0};
  while (begin < pooled.size()) {
    auto end = begin + 1U;
    while (end < pooled.size() && pooled[end].value == pooled[begin].value) {
      end += 1U;
    }
    const auto ties = static_cast<double>(end - begin);
    const auto averageRank =
        (static_cast<double>(begin) + 1.0 + static_cast<double>(end)) / TWO;
    for (auto index = begin; index < end; ++index) {
      if (pooled[index].fromFirst) {
        firstRankSum += averageRank;
      }
    }
    tieTerm += ties * ties * ties - ties;
    begin = end;
  }
  const auto statistic = firstRankSum - firstCount * (firstCount + 1.0) / TWO;
  const auto mean = firstCount * secondCount / TWO;
  const auto variance = firstCount * secondCount / TWELVE *
                        ((total + 1.0) - tieTerm / (total * (total - 1.0)));
  if (variance <= 0.0) {
    return 1.0;
  }
  const auto deviation = std::abs(statistic - mean);
  const auto corrected = deviation > HALF ? deviation - HALF : 0.0;
  const auto z = corrected / std::sqrt(variance);
  return std::erfc(z / SQRT_TWO);
}
}
