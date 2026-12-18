#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <vector>

namespace nacar::measure
{
struct MeasureRequest
{
  std::filesystem::path program;
  std::vector<std::string> arguments;
  std::chrono::seconds idleWindow{0};
  std::chrono::seconds timeout{0};
};

struct Measurement
{
  double coldStartMs = 0.0;
  std::uint64_t peakRssBytes = 0;
  std::optional<std::uint64_t> idleWakeups;
  std::uint64_t idleFrames = 0;
  std::chrono::milliseconds idleElapsed{0};
};

Result<Measurement> runMeasurement(const MeasureRequest& request);
std::string formatMetrics(const Measurement& measurement);
}
