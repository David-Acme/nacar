#include "bench-metrics.hxx"
#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "frame/text-store.hxx"
#include "render/atlas/atlas.hxx"
#include "runtime/bridge/bridge.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::bridge::Bridge;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::test_support::BenchMetric;
using nacar::test_support::writeBenchMetrics;
using nacar::vm::Machine;

constexpr auto RECT_COUNT = std::size_t{1000};
constexpr auto WARM_UP_FRAMES = std::size_t{50};
constexpr auto SAMPLES = std::size_t{2000};
constexpr auto VIEWPORT = Viewport{.width = 800.0F, .height = 600.0F};
constexpr auto AMOUNT_LOCAL = std::uint32_t{5};
constexpr auto MICRO_PER_DP = std::int64_t{1000000};
constexpr auto PERCENT_95 = 0.95;

std::string manyRects()
{
  auto source =
      std::string{"export component Many {\n    in property amount: length\n"};
  for (auto index = std::size_t{0}; index < RECT_COUNT; ++index) {
    source += "    Rect {\n        x: root.amount\n        width: 4dp\n        "
              "height: 4dp\n    }\n";
  }
  source += "}\n";
  return source;
}

std::unique_ptr<Machine> load(const std::string& source)
{
  const auto parsed = nacar::syntax::parse(source);
  const auto checked = nacar::check::check(*parsed);
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  const auto bytes = nacar::vm::encodeBlob(*emitted);
  auto machine = nacar::vm::loadBlob(*bytes);
  return std::move(*machine);
}
}

int main()
{
  auto machine = load(manyRects());
  auto scene = Scene::create();
  auto text =
      nacar::frame::TextStore::create(nacar::render::DESKTOP_ATLAS_CONFIG);
  auto bridge = Bridge::create(nacar::bridge::CreateParams{.machine = *machine,
                                                           .scene = *scene,
                                                           .text = **text});
  static_cast<void>(scene->update(VIEWPORT));
  const auto amountSlot =
      machine->program().elements[0].firstSlot + AMOUNT_LOCAL;

  auto nanoseconds = std::vector<double>{};
  nanoseconds.reserve(SAMPLES);
  auto changed = std::size_t{0};
  for (auto step = std::size_t{0}; step < WARM_UP_FRAMES + SAMPLES; ++step) {
    static_cast<void>(machine->begin());
    static_cast<void>(
        machine->writeLength(amountSlot,
                             static_cast<std::int64_t>(step) * MICRO_PER_DP));
    const auto committed = machine->commit();
    const auto started = std::chrono::steady_clock::now();
    static_cast<void>(bridge->apply(*committed));
    const auto finished = std::chrono::steady_clock::now();
    changed = committed->size();
    if (step >= WARM_UP_FRAMES) {
      nanoseconds.push_back(static_cast<double>(
          std::chrono::duration_cast<std::chrono::nanoseconds>(finished -
                                                               started)
              .count()));
    }
  }
  std::ranges::sort(nanoseconds);
  const auto p95 = nanoseconds[static_cast<std::size_t>(
      PERCENT_95 * static_cast<double>(nanoseconds.size() - 1))];

  const auto written = writeBenchMetrics({
      BenchMetric{.name = "runtime-bridge-apply-changed-slots",
                  .value = static_cast<double>(changed),
                  .unit = "slots"},
      BenchMetric{.name = "runtime-bridge-apply-p95-ns",
                  .value = p95,
                  .unit = "ns"},
  });
  return written ? 0 : 1;
}
