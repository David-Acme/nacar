#include "bench-metrics.hxx"
#include "bench-scene.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <nacar/layout/style.hxx>
#include <sstream>
#include <utility>
#include <vector>
#include <yoga/node/Node.h>

namespace
{
using nacar::Length;
using nacar::LengthUnit;
using nacar::Style;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::test_support::BenchMetric;
using nacar::test_support::buildFanOutScene;
using nacar::test_support::elapsedNanoseconds;
using nacar::test_support::median;
using nacar::test_support::peakResidentBytes;
using nacar::test_support::queryPoint;
using nacar::test_support::sizedStyle;
using nacar::test_support::VIEWPORT;
using nacar::test_support::writeBenchMetrics;

constexpr auto REPEATS = std::size_t{5};
constexpr auto HIT_TESTS = std::size_t{10000};
constexpr auto LAYOUT_PASSES = std::size_t{300};
constexpr auto COLOUR_UPDATES = std::size_t{500};
constexpr auto ROOT_BRANCHING = std::size_t{3};
constexpr auto BRANCHING_SPAN = std::size_t{3};
constexpr auto LEAF_LEVEL = std::size_t{5};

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
}

int main()
{
  auto built = buildFanOutScene();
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
  };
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
