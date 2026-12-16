#include "bench-metrics.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <nacar/layout/style.hxx>
#include <ratio>
#include <sstream>
#include <string_view>
#include <utility>
#include <vector>
#include <yoga/node/Node.h>

namespace
{
using nacar::Length;
using nacar::LengthUnit;
using nacar::PositionType;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Point;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::test_support::BenchMetric;
using nacar::test_support::peakResidentBytes;
using nacar::test_support::writeBenchMetrics;

constexpr auto NODE_COUNT = std::size_t{10000};
constexpr auto REPEATS = std::size_t{5};
constexpr auto HIT_TESTS = std::size_t{10000};
constexpr auto VIEWPORT = Viewport{.width = 1920.0F, .height = 1080.0F};
constexpr auto FAN_OUT = std::size_t{5};
constexpr auto LAYOUT_PASSES = std::size_t{300};
constexpr auto ROOT_BRANCHING = std::size_t{3};
constexpr auto BRANCHING_SPAN = std::size_t{3};
constexpr auto LEAF_LEVEL = std::size_t{5};
constexpr auto COLOUR_UPDATES = std::size_t{500};
constexpr auto CHAIN_COUNT = std::size_t{10};
constexpr auto CHAIN_DEPTH = std::size_t{1000};
constexpr auto PERCENT = std::size_t{100};
constexpr auto P50 = std::size_t{50};
constexpr auto P95 = std::size_t{95};
constexpr auto CLOCK_SAMPLES = std::size_t{10000};

Style sizedStyle(float width, float height)
{
  auto style = Style{};
  style.width = Length{.unit = LengthUnit::points, .value = width};
  style.height = Length{.unit = LengthUnit::points, .value = height};
  return style;
}

Length points(float value)
{
  return Length{.unit = LengthUnit::points, .value = value};
}

Style containerStyle(std::size_t level)
{
  auto style = Style{};
  style.flexDirection = level % 2U == 0U ? nacar::FlexDirection::row
                                         : nacar::FlexDirection::column;
  style.wrap = level % 3U == 1U ? nacar::Wrap::wrap : nacar::Wrap::noWrap;
  style.padding = nacar::Edges<Length>{.left = points(1.0F),
                                       .top = points(1.0F),
                                       .right = points(1.0F),
                                       .bottom = points(1.0F)};
  style.gap = nacar::Gap{.row = points(2.0F), .column = points(2.0F)};
  return style;
}

struct Pending
{
  NodeHandle parent;
  std::size_t level;
};

struct Nested
{
  Scene scene;
  std::vector<NodeHandle> leaves;

  void grow(NodeHandle rootNode)
  {
    auto pending =
        std::vector<Pending>{Pending{.parent = rootNode, .level = 0U}};
    while (!pending.empty()) {
      const auto current = pending.back();
      pending.pop_back();
      const auto childLevel = current.level + 1U;
      const auto childCount = ROOT_BRANCHING + current.level % BRANCHING_SPAN;
      for (auto index = std::size_t{0}; index < childCount; ++index) {
        const auto node = scene.createNode(NodeKind::rect);
        if (childLevel == LEAF_LEVEL) {
          const auto leafIndex = leaves.size();
          static_cast<void>(
              scene.setStyle(*node, sizedStyle(4.0F + static_cast<float>(
                                                          leafIndex % 7U),
                                               3.0F + static_cast<float>(
                                                          leafIndex % 5U))));
          leaves.push_back(*node);
        }
        else {
          static_cast<void>(scene.setStyle(*node, containerStyle(childLevel)));
        }
        static_cast<void>(scene.appendChild(current.parent, *node));
        if (childLevel != LEAF_LEVEL) {
          pending.push_back(Pending{.parent = *node, .level = childLevel});
        }
      }
    }
  }
};

Nested buildNested()
{
  auto created = Scene::create();
  auto nested = Nested{.scene = std::move(*created), .leaves = {}};
  nested.grow(nested.scene.root());
  static_cast<void>(nested.scene.update(VIEWPORT));
  return nested;
}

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

struct Built
{
  Scene scene;
  std::vector<NodeHandle> handles;
};

Built build()
{
  auto created = Scene::create();
  auto built = Built{.scene = std::move(*created), .handles = {}};
  built.handles.reserve(NODE_COUNT);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    auto node = built.scene.createNode(NodeKind::rect);
    static_cast<void>(built.scene.setStyle(*node, sizedStyle(12.0F, 6.0F)));
    const auto parent = built.handles.empty() || index % FAN_OUT == 0
                            ? built.scene.root()
                            : built.handles[(index * 7) % built.handles.size()];
    static_cast<void>(built.scene.appendChild(parent, *node));
    built.handles.push_back(*node);
  }
  for (const auto node : built.handles) {
    static_cast<void>(built.scene.setFill(node, Color{.red = 1}));
  }
  static_cast<void>(built.scene.update(VIEWPORT));
  return built;
}

Built buildDeep()
{
  auto created = Scene::create();
  auto built = Built{.scene = std::move(*created), .handles = {}};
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

Built buildOverlap(bool topmostHitTestable)
{
  auto created = Scene::create();
  auto built = Built{.scene = std::move(*created), .handles = {}};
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

Point queryPoint(std::size_t test)
{
  return Point{.x = static_cast<float>((test * 37) % 1920U),
               .y = static_cast<float>((test * 91) % 1080U)};
}

template <typename Action>
double elapsedNanoseconds(Action action)
{
  const auto start = std::chrono::steady_clock::now();
  action();
  const auto end = std::chrono::steady_clock::now();
  return std::chrono::duration<double, std::nano>(end - start).count();
}

double median(std::vector<double>& samples)
{
  std::ranges::sort(samples);
  return samples[samples.size() / 2U];
}

double percentile(std::vector<double>& samples, std::size_t percent)
{
  std::ranges::sort(samples);
  const auto rank = samples.size() * percent / PERCENT;
  return samples[std::min(rank, samples.size() - 1U)];
}

std::vector<double> queryLatencies(const Scene& scene, std::size_t& hits)
{
  auto latencies = std::vector<double>{};
  latencies.reserve(HIT_TESTS);
  for (auto test = std::size_t{0}; test < HIT_TESTS; ++test) {
    const auto point = queryPoint(test);
    const auto start = std::chrono::steady_clock::now();
    const auto hit = scene.hitTest(point);
    const auto end = std::chrono::steady_clock::now();
    hits += hit.has_value() ? 1U : 0U;
    latencies.push_back(
        std::chrono::duration<double, std::nano>(end - start).count());
  }
  return latencies;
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

void addLatencyMetrics(std::vector<BenchMetric>& metrics,
                       std::string_view p50Name, std::string_view p95Name,
                       const Scene& scene, std::size_t& hits)
{
  auto latencies = queryLatencies(scene, hits);
  const auto p50 = percentile(latencies, P50);
  const auto p95 = percentile(latencies, P95);
  metrics.push_back(BenchMetric{.name = p50Name, .value = p50, .unit = "ns"});
  metrics.push_back(BenchMetric{.name = p95Name, .value = p95, .unit = "ns"});
}
}

int main()
{
  auto built = build();
  auto& scene = built.scene;
  const auto& handles = built.handles;
  auto nested = buildNested();

  auto colour = std::vector<double>{};
  auto move = std::vector<double>{};
  auto hits = std::vector<double>{};
  auto layout = std::vector<double>{};
  auto nestedLayout = std::vector<double>{};
  for (auto repeat = std::size_t{0}; repeat < REPEATS; ++repeat) {
    colour.push_back(
        elapsedNanoseconds([&] {
          for (auto step = std::size_t{0}; step < COLOUR_UPDATES; ++step) {
            static_cast<void>(
                scene.setFill(handles[(step * 97 + repeat) % handles.size()],
                              Color{.red = static_cast<std::uint8_t>(
                                        step % 250 + 1)}));
            static_cast<void>(scene.update(VIEWPORT));
          }
        }) /
        static_cast<double>(COLOUR_UPDATES));
    const auto target = repeat % 2U == 0U ? scene.root() : handles[5];
    move.push_back(elapsedNanoseconds([&] {
      static_cast<void>(scene.reparent(handles[0], target));
      static_cast<void>(scene.update(VIEWPORT));
    }));
    hits.push_back(elapsedNanoseconds([&] {
      auto hit = std::size_t{0};
      for (auto test = std::size_t{0}; test < HIT_TESTS; ++test) {
        hit += scene.hitTest(queryPoint(test)).has_value() ? 1U : 0U;
      }
      if (hit == 0U) {
        static_cast<void>(std::fputs("no hits\n", stdout));
      }
    }));
    layout.push_back(
        elapsedNanoseconds([&] {
          for (auto pass = std::size_t{0}; pass < LAYOUT_PASSES; ++pass) {
            const auto node = handles[(pass * 13) % handles.size()];
            static_cast<void>(
                scene.setStyle(node,
                               sizedStyle(static_cast<float>(4 + pass % 9),
                                          6.0F)));
            static_cast<void>(scene.update(VIEWPORT));
          }
        }) /
        static_cast<double>(LAYOUT_PASSES));
    nestedLayout.push_back(
        elapsedNanoseconds([&] {
          for (auto pass = std::size_t{0}; pass < LAYOUT_PASSES; ++pass) {
            const auto leaf = nested.leaves[(pass * 37) % nested.leaves.size()];
            static_cast<void>(
                nested.scene.setStyle(leaf, sizedStyle(static_cast<float>(
                                                           4 + pass % 9),
                                                       6.0F)));
            static_cast<void>(nested.scene.update(VIEWPORT));
          }
        }) /
        static_cast<double>(LAYOUT_PASSES));
  }

  auto fanOutHits = std::size_t{0};
  auto deepHits = std::size_t{0};
  auto overlapHits = std::size_t{0};
  auto skippedHits = std::size_t{0};
  const auto deep = buildDeep();
  const auto overlap = buildOverlap(true);
  const auto skipped = buildOverlap(false);

  const auto footprint = Scene::footprint();
  auto metrics = std::vector<BenchMetric>{
      BenchMetric{.name = "colour-update-ns",
                  .value = median(colour),
                  .unit = "ns"},
      BenchMetric{.name = "move-subtree-update-ns",
                  .value = median(move),
                  .unit = "ns"},
      BenchMetric{.name = "hit-tests-10k-ns",
                  .value = median(hits),
                  .unit = "ns"},
      BenchMetric{.name = "layout-pass-ns",
                  .value = median(layout),
                  .unit = "ns"},
      BenchMetric{.name = "nested-layout-pass-ns",
                  .value = median(nestedLayout),
                  .unit = "ns"},
      BenchMetric{.name = "hot-bytes-per-node",
                  .value = static_cast<double>(footprint.hotBytesPerNode),
                  .unit = "bytes"},
      BenchMetric{.name = "cold-fill-row-bytes",
                  .value = static_cast<double>(footprint.fillRowBytes),
                  .unit = "bytes"},
      BenchMetric{.name = "cold-sparse-index-bytes-per-slot",
                  .value =
                      static_cast<double>(footprint.sparseIndexBytesPerSlot),
                  .unit = "bytes"},
      BenchMetric{.name = "yoga-node-bytes",
                  .value = static_cast<double>(sizeof(facebook::yoga::Node)),
                  .unit = "bytes"},
      BenchMetric{.name = "clock-read-ns",
                  .value = clockReadNanoseconds(),
                  .unit = "ns"},
  };
  addLatencyMetrics(metrics, "hit-fan-out-p50-ns", "hit-fan-out-p95-ns", scene,
                    fanOutHits);
  addLatencyMetrics(metrics, "hit-deep-p50-ns", "hit-deep-p95-ns", deep.scene,
                    deepHits);
  addLatencyMetrics(metrics, "hit-overlap-p50-ns", "hit-overlap-p95-ns",
                    overlap.scene, overlapHits);
  addLatencyMetrics(metrics, "hit-overlap-skipped-p50-ns",
                    "hit-overlap-skipped-p95-ns", skipped.scene, skippedHits);
  if (fanOutHits + deepHits + overlapHits + skippedHits == 0U) {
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
