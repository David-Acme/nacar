#include "bench-metrics.hxx"
#include "bench-scene.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <nacar/layout/style.hxx>
#include <ratio>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::Length;
using nacar::LengthUnit;
using nacar::PositionType;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::test_support::BenchMetric;
using nacar::test_support::buildFanOutScene;
using nacar::test_support::BuiltScene;
using nacar::test_support::median;
using nacar::test_support::peakResidentBytes;
using nacar::test_support::queryPoint;
using nacar::test_support::VIEWPORT;
using nacar::test_support::writeBenchMetrics;

constexpr auto NODE_COUNT = std::size_t{10000};
constexpr auto HIT_TESTS = std::size_t{10000};
constexpr auto CHAIN_COUNT = std::size_t{10};
constexpr auto CHAIN_DEPTH = std::size_t{1000};
constexpr auto CLOCK_SAMPLES = std::size_t{10000};
constexpr auto PERCENT = std::size_t{100};
constexpr auto P50 = std::size_t{50};
constexpr auto P95 = std::size_t{95};

struct LatencyCase
{
  std::string_view p50Name;
  std::string_view p95Name;
  const Scene& scene;
};

Style coveringStyle()
{
  auto style = Style{};
  style.positionType = PositionType::absolute;
  style.width = Length{.unit = LengthUnit::points, .value = VIEWPORT.width};
  style.height = Length{.unit = LengthUnit::points, .value = VIEWPORT.height};
  style.inset.left = Length{.unit = LengthUnit::points, .value = 0.0F};
  style.inset.top = Length{.unit = LengthUnit::points, .value = 0.0F};
  return style;
}

BuiltScene buildDeep()
{
  auto created = Scene::create();
  auto built = BuiltScene{.scene = std::move(*created), .handles = {}};
  built.handles.reserve(NODE_COUNT);
  for (auto chain = std::size_t{0}; chain < CHAIN_COUNT; ++chain) {
    auto parent = built.scene.root();
    for (auto depth = std::size_t{0}; depth < CHAIN_DEPTH; ++depth) {
      auto node = built.scene.createNode(NodeKind::rect);
      static_cast<void>(built.scene.setStyle(*node, coveringStyle()));
      static_cast<void>(built.scene.appendChild(parent, *node));
      built.handles.push_back(*node);
      parent = *node;
    }
  }
  for (const auto node : built.handles) {
    static_cast<void>(built.scene.setFill(node, Color{.red = 1}));
  }
  static_cast<void>(built.scene.update(VIEWPORT));
  return built;
}

BuiltScene buildOverlap(bool topmostHitTestable)
{
  auto created = Scene::create();
  auto built = BuiltScene{.scene = std::move(*created), .handles = {}};
  built.handles.reserve(NODE_COUNT);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    auto node = built.scene.createNode(NodeKind::rect);
    static_cast<void>(built.scene.setStyle(*node, coveringStyle()));
    static_cast<void>(built.scene.appendChild(built.scene.root(), *node));
    if (!topmostHitTestable && index > 0) {
      static_cast<void>(built.scene.setHitTestable(*node, false));
    }
    built.handles.push_back(*node);
  }
  for (const auto node : built.handles) {
    static_cast<void>(built.scene.setFill(node, Color{.red = 1}));
  }
  static_cast<void>(built.scene.update(VIEWPORT));
  return built;
}

double percentile(std::vector<double>& samples, std::size_t percent)
{
  std::ranges::sort(samples);
  const auto rank = samples.size() * percent / PERCENT;
  return samples[std::min(rank, samples.size() - 1U)];
}

std::size_t addLatencyMetrics(std::vector<BenchMetric>& metrics,
                              const LatencyCase& latency)
{
  auto latencies = std::vector<double>{};
  latencies.reserve(HIT_TESTS);
  auto hits = std::size_t{0};
  for (auto test = std::size_t{0}; test < HIT_TESTS; ++test) {
    const auto point = queryPoint(test);
    const auto start = std::chrono::steady_clock::now();
    const auto hit = latency.scene.hitTest(point);
    const auto end = std::chrono::steady_clock::now();
    hits += hit.has_value() ? 1U : 0U;
    latencies.push_back(
        std::chrono::duration<double, std::nano>(end - start).count());
  }
  const auto p50 = percentile(latencies, P50);
  const auto p95 = percentile(latencies, P95);
  metrics.push_back(
      BenchMetric{.name = latency.p50Name, .value = p50, .unit = "ns"});
  metrics.push_back(
      BenchMetric{.name = latency.p95Name, .value = p95, .unit = "ns"});
  return hits;
}

double clockReadNanoseconds()
{
  auto samples = std::vector<double>{};
  samples.reserve(CLOCK_SAMPLES);
  for (auto sample = std::size_t{0}; sample < CLOCK_SAMPLES; ++sample) {
    const auto start = std::chrono::steady_clock::now();
    const auto end = std::chrono::steady_clock::now();
    samples.push_back(
        std::chrono::duration<double, std::nano>(end - start).count());
  }
  return median(samples);
}
}

int main()
{
  auto metrics = std::vector<BenchMetric>{};
  auto hits = std::size_t{0};
  {
    const auto fanOut = buildFanOutScene();
    hits +=
        addLatencyMetrics(metrics, LatencyCase{.p50Name = "hit-fan-out-p50-ns",
                                               .p95Name = "hit-fan-out-p95-ns",
                                               .scene = fanOut.scene});
  }
  {
    const auto deep = buildDeep();
    hits += addLatencyMetrics(metrics, LatencyCase{.p50Name = "hit-deep-p50-ns",
                                                   .p95Name = "hit-deep-p95-ns",
                                                   .scene = deep.scene});
  }
  {
    const auto overlap = buildOverlap(true);
    hits +=
        addLatencyMetrics(metrics, LatencyCase{.p50Name = "hit-overlap-p50-ns",
                                               .p95Name = "hit-overlap-p95-ns",
                                               .scene = overlap.scene});
  }
  {
    const auto skipped = buildOverlap(false);
    hits +=
        addLatencyMetrics(metrics,
                          LatencyCase{.p50Name = "hit-overlap-skipped-p50-ns",
                                      .p95Name = "hit-overlap-skipped-p95-ns",
                                      .scene = skipped.scene});
  }
  metrics.push_back(BenchMetric{.name = "clock-read-ns",
                                .value = clockReadNanoseconds(),
                                .unit = "ns"});
  if (hits == 0U) {
    static_cast<void>(std::fputs("no hits\n", stdout));
  }
  if (const auto peak = peakResidentBytes(); peak > 0) {
    metrics.push_back(BenchMetric{.name = "peak-rss",
                                  .value = static_cast<double>(peak),
                                  .unit = "bytes"});
  }
  auto out = std::ostringstream{};
  for (const auto& metric : metrics) {
    out << metric.name << " " << metric.value << "\n";
  }
  static_cast<void>(std::fputs(out.str().c_str(), stdout));
  return writeBenchMetrics(metrics) ? 0 : 1;
}
