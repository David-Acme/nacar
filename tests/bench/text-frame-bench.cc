#include "bench-metrics.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/text-store.hxx"
#include "render/atlas/atlas.hxx"
#include "scene/scene.hxx"
#include "text/fonts/font-query.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <ios>
#include <iterator>
#include <memory>
#include <nacar/layout/style.hxx>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::Style;
using nacar::frame::DisplayListBuilder;
using nacar::frame::TextSpec;
using nacar::frame::TextStore;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::test_support::BenchMetric;
using nacar::test_support::writeBenchMetrics;

constexpr auto NODE_COUNT = std::size_t{200};
constexpr auto FIRST_ROUNDS = std::size_t{50};
constexpr auto CHANGE_ROUNDS = std::size_t{5};
constexpr auto SIZE_DP = 16.0F;
constexpr auto FONT_PATH = std::string_view{NACAR_BENCH_FONT_PATH};
constexpr auto VIEWPORT = Viewport{.width = 240.0F, .height = 4800.0F};
constexpr auto PERCENT = std::size_t{100};
constexpr auto P50 = std::size_t{50};
constexpr auto P95 = std::size_t{95};
constexpr auto FIRST_MODE = std::string_view{"first"};
constexpr auto CHANGE_MODE = std::string_view{"change"};
constexpr auto INSTRUCTIONS_MODE = std::string_view{"instructions"};
constexpr auto INSTRUCTIONS_FIRST_ROUNDS = std::size_t{5};
constexpr auto INSTRUCTIONS_CHANGE_ROUNDS = std::size_t{1};

struct Workload
{
  std::unique_ptr<TextStore> store;
  std::unique_ptr<Scene> scene;
  std::vector<NodeHandle> nodes;
  std::vector<std::string> hola;
  std::vector<std::string> adios;
  std::uint32_t font = 0;
};

struct NodeText
{
  std::size_t index;
  const std::string& text;
};

std::vector<std::byte> readFont()
{
  auto file = std::ifstream{std::string{FONT_PATH}, std::ios::binary};
  const auto contents = std::string{std::istreambuf_iterator<char>{file},
                                    std::istreambuf_iterator<char>{}};
  auto bytes = std::vector<std::byte>{};
  bytes.reserve(contents.size());
  std::ranges::transform(contents, std::back_inserter(bytes), [](char value) {
    return static_cast<std::byte>(value);
  });
  return bytes;
}

bool makeWorkload(Workload& work, const std::vector<std::byte>& font)
{
  auto created = TextStore::create(nacar::render::DESKTOP_ATLAS_CONFIG);
  if (!created.has_value()) {
    return false;
  }
  work.store = std::move(*created);
  auto made = Scene::create();
  if (!made.has_value()) {
    return false;
  }
  work.scene = std::make_unique<Scene>(std::move(*made));
  const auto added = work.store->addFont(font, nacar::text::fonts::FontFile{});
  if (!added.has_value()) {
    return false;
  }
  work.font = *added;
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    const auto resource = static_cast<std::uint32_t>(index + 1U);
    auto createdNode = work.scene->createNode(NodeKind::text);
    if (!createdNode.has_value()) {
      return false;
    }
    const auto node = *createdNode;
    if (!work.scene->setStyle(node, Style{}).has_value() ||
        !work.scene->appendChild(work.scene->root(), node).has_value() ||
        !work.scene->setResource(node, resource).has_value() ||
        !work.scene->setMeasure(node, work.store->measureOf(resource))
             .has_value() ||
        !work.scene->setPaintExtent(node, work.store->extentOf(resource))
             .has_value() ||
        !work.scene
             ->setFill(node,
                       Color{.red = 0, .green = 0, .blue = 0, .alpha = 255})
             .has_value()) {
      return false;
    }
    work.nodes.push_back(node);
    work.hola.push_back("Hola, mundo " + std::to_string(index));
    work.adios.push_back("Adios, mundo " + std::to_string(index));
  }
  return true;
}

bool setTextOfNode(Workload& work, const NodeText& node)
{
  return work.store
      ->setText(
          TextSpec{.resource = static_cast<std::uint32_t>(node.index + 1U),
                   .font = work.font,
                   .sizeDp = SIZE_DP,
                   .text = node.text})
      .has_value();
}

bool remeasureNode(Workload& work, std::size_t index)
{
  return work.scene
      ->setMeasure(work.nodes[index],
                   work.store->measureOf(
                       static_cast<std::uint32_t>(index + 1U)))
      .has_value();
}

bool buildFrame(Workload& work, DisplayListBuilder& builder)
{
  return work.scene->update(VIEWPORT).has_value() &&
         builder.build(*work.scene, VIEWPORT).has_value();
}

double nanoseconds(std::chrono::steady_clock::time_point start)
{
  return static_cast<double>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now() - start)
          .count());
}

double percentile(std::vector<double> samples, std::size_t percent)
{
  std::ranges::sort(samples);
  const auto rank = (samples.size() * percent + PERCENT - 1U) / PERCENT;
  return samples[rank - 1U];
}
}

int main(int argc, char* const* argv)
{
  const auto mode = argc > 1 ? std::string_view{argv[1]} : std::string_view{};
  const auto counted = mode == INSTRUCTIONS_MODE;
  const auto runFirst = mode.empty() || mode == FIRST_MODE || counted;
  const auto runChange = mode.empty() || mode == CHANGE_MODE || counted;
  const auto firstRounds = counted ? INSTRUCTIONS_FIRST_ROUNDS : FIRST_ROUNDS;
  const auto changeRounds =
      counted ? INSTRUCTIONS_CHANGE_ROUNDS : CHANGE_ROUNDS;
  const auto font = readFont();
  auto firstSamples = std::vector<double>{};
  for (auto round = std::size_t{0}; runFirst && round < firstRounds; ++round) {
    auto work = Workload{};
    if (!makeWorkload(work, font)) {
      return 1;
    }
    auto builder = DisplayListBuilder{work.store.get()};
    const auto start = std::chrono::steady_clock::now();
    for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
      if (!setTextOfNode(work,
                         NodeText{.index = index, .text = work.hola[index]})) {
        return 1;
      }
    }
    if (!buildFrame(work, builder)) {
      return 1;
    }
    firstSamples.push_back(nanoseconds(start));
  }

  auto changeSamples = std::vector<double>{};
  if (runChange) {
    auto work = Workload{};
    if (!makeWorkload(work, font)) {
      return 1;
    }
    auto builder = DisplayListBuilder{work.store.get()};
    for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
      if (!setTextOfNode(work,
                         NodeText{.index = index, .text = work.hola[index]}) ||
          !buildFrame(work, builder)) {
        return 1;
      }
    }
    for (auto step = std::size_t{0}; step < NODE_COUNT * changeRounds; ++step) {
      const auto index = step % NODE_COUNT;
      const auto& text = step % 2U == 0U ? work.adios[index] : work.hola[index];
      const auto start = std::chrono::steady_clock::now();
      if (!setTextOfNode(work, NodeText{.index = index, .text = text}) ||
          !remeasureNode(work, index) || !buildFrame(work, builder)) {
        return 1;
      }
      changeSamples.push_back(nanoseconds(start));
    }
  }

  auto metrics = std::vector<BenchMetric>{};
  if (runFirst) {
    metrics.push_back(BenchMetric{.name = "text-frame-first-p50-ns",
                                  .value = percentile(firstSamples, P50),
                                  .unit = "ns"});
    metrics.push_back(BenchMetric{.name = "text-frame-first-p95-ns",
                                  .value = percentile(firstSamples, P95),
                                  .unit = "ns"});
  }
  if (runChange) {
    metrics.push_back(BenchMetric{.name = "text-frame-change-p50-ns",
                                  .value = percentile(changeSamples, P50),
                                  .unit = "ns"});
    metrics.push_back(BenchMetric{.name = "text-frame-change-p95-ns",
                                  .value = percentile(changeSamples, P95),
                                  .unit = "ns"});
  }
  auto out = std::ostringstream{};
  for (const auto& metric : metrics) {
    out << metric.name << " " << metric.value << "\n";
  }
  static_cast<void>(std::fputs(out.str().c_str(), stdout));
  return writeBenchMetrics(metrics) ? 0 : 1;
}
