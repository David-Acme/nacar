#include "bench-metrics.hxx"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <ios>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::test_support
{
namespace
{
constexpr auto METRICS_FILE_VARIABLE = "NACAR_BENCH_METRICS_FILE";
constexpr auto STATUS_FILE = "/proc/self/status";
constexpr auto HIGH_WATER_KEY = std::string_view{"VmHWM:"};
constexpr auto KIBIBYTE = std::uint64_t{1024};
}

bool writeBenchMetrics(const std::vector<BenchMetric>& metrics)
{
  const auto* path = std::getenv(METRICS_FILE_VARIABLE);
  if (path == nullptr) {
    return true;
  }
  auto file = std::ofstream{path, std::ios::app};
  if (!file) {
    return false;
  }
  file << std::setprecision(std::numeric_limits<double>::max_digits10);
  for (const auto& metric : metrics) {
    file << metric.name << " " << metric.value << " " << metric.unit << "\n";
  }
  file.close();
  return !file.fail();
}

std::uint64_t peakResidentBytes()
{
  auto status = std::ifstream{STATUS_FILE};
  auto line = std::string{};
  while (std::getline(status, line)) {
    if (!std::string_view{line}.starts_with(HIGH_WATER_KEY)) {
      continue;
    }
    const auto digits = std::string_view{line}.substr(HIGH_WATER_KEY.size());
    const auto first = digits.find_first_of("0123456789");
    if (first == std::string_view::npos) {
      return 0;
    }
    auto kibibytes = std::uint64_t{0};
    const auto text = digits.substr(first);
    const auto parsed =
        std::from_chars(text.data(), text.data() + text.size(), kibibytes);
    return parsed.ec == std::errc{} ? kibibytes * KIBIBYTE : 0;
  }
  return 0;
}
}
