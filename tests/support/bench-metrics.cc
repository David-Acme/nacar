#include "bench-metrics.hxx"

#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace nacar::test_support
{
namespace
{
constexpr auto METRICS_FILE_VARIABLE = "NACAR_BENCH_METRICS_FILE";
}

bool writeBenchMetrics(const std::vector<BenchMetric>& metrics)
{
  const auto* path = std::getenv(METRICS_FILE_VARIABLE);
  if (path == nullptr) {
    return true;
  }
  auto* file = std::fopen(path, "a");
  if (file == nullptr) {
    return false;
  }
  auto out = std::ostringstream{};
  out << std::setprecision(std::numeric_limits<double>::max_digits10);
  for (const auto& metric : metrics) {
    out << metric.name << " " << metric.value << " " << metric.unit << "\n";
  }
  const auto text = out.str();
  const auto written = std::fwrite(text.data(), 1, text.size(), file);
  const auto closed = std::fclose(file);
  return written == text.size() && closed == 0;
}
}
