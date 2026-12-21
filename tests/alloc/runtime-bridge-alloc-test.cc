#include "allocation-counter.hxx"
#include "bridge-text-store.hxx"
#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/bridge/bridge.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtimeBridgeAllocFonts.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::bridge::Bridge;
using nacar::bridge::CreateParams;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::vm::Machine;

constexpr auto RECT_COUNT = std::size_t{1000};
constexpr auto WARM_UP_FRAMES = std::size_t{10};
constexpr auto FRAMES = std::size_t{200};
constexpr auto VIEWPORT = Viewport{.width = 800.0F, .height = 600.0F};
constexpr auto AMOUNT_LOCAL = std::size_t{5};
constexpr auto LABEL_LOCAL = std::size_t{6};
constexpr auto MICRO_PER_DP = std::int64_t{1000000};

struct Run
{
  Machine& machine;
  Bridge& bridge;
  std::size_t failures = 0;
  std::size_t allocated = 0;
};

std::string manyRects()
{
  auto source = std::string{"export component Many {\n    in property amount: "
                            "length\n    in property label: string\n"};
  for (auto index = std::size_t{0}; index < RECT_COUNT; ++index) {
    source += "    Rect {\n        x: root.amount\n        width: 4dp\n        "
              "height: 4dp\n    }\n";
  }
  source +=
      "    Text {\n        text: root.label\n        fontSize: 14dp\n    }\n";
  source += "}\n";
  return source;
}

std::unique_ptr<Machine> load(const std::string& source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  REQUIRE(emitted.has_value());
  const auto bytes = nacar::vm::encodeBlob(*emitted);
  REQUIRE(bytes.has_value());
  auto machine = nacar::vm::loadBlob(*bytes);
  REQUIRE(machine.has_value());
  return std::move(*machine);
}

std::size_t amountSlot(const Machine& machine)
{
  return machine.program().elements[0].firstSlot + AMOUNT_LOCAL;
}

std::uint32_t labelSlot(const Machine& machine)
{
  return static_cast<std::uint32_t>(machine.program().elements[0].firstSlot +
                                    LABEL_LOCAL);
}

void frame(Run& run, std::int64_t step)
{
  if (!run.machine.begin().has_value()) {
    ++run.failures;
  }
  if (!run.machine
           .writeLength(static_cast<std::uint32_t>(amountSlot(run.machine)),
                        step * MICRO_PER_DP)
           .has_value()) {
    ++run.failures;
  }
  if (!run.machine.writeString(labelSlot(run.machine), "Hola").has_value()) {
    ++run.failures;
  }
  const auto committed = run.machine.commit();
  if (!committed.has_value()) {
    ++run.failures;
    return;
  }
  const auto before = nacar::test::allocationCount();
  const auto applied = run.bridge.apply(*committed);
  run.allocated += nacar::test::allocationCount() - before;
  if (!applied.has_value()) {
    ++run.failures;
  }
}
}

TEST_CASE("applying a frame's changed slots allocates nothing after warm-up",
          "[runtime-bridge][alloc]")
{
  auto machine = load(manyRects());
  auto scene = Scene::create();
  REQUIRE(scene.has_value());
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeAllocFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = *machine, .scene = *scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene->update(VIEWPORT).has_value());

  auto warm = Run{.machine = *machine, .bridge = *bridge};
  for (auto step = std::size_t{0}; step < WARM_UP_FRAMES; ++step) {
    frame(warm, static_cast<std::int64_t>(step));
  }

  const auto textWrites = bridge->textWrites();
  auto run = Run{.machine = *machine, .bridge = *bridge};
  for (auto step = std::size_t{0}; step < FRAMES; ++step) {
    frame(run, static_cast<std::int64_t>(step + WARM_UP_FRAMES));
  }

  CHECK(run.failures == 0);
  CHECK(run.allocated == 0);
  CHECK(bridge->textWrites() == textWrites);
}

TEST_CASE(
    "the allocation counter sees an allocation inside the measured window",
    "[runtime-bridge][alloc]")
{
  const auto before = nacar::test::allocationCount();
  const auto probe = std::vector<std::uint64_t>(before % 7U + 16U);
  const std::uint64_t* volatile sink = probe.data();
  const auto allocated = nacar::test::allocationCount() - before;
  CHECK(sink == probe.data());
  CHECK(probe.size() >= 16U);
  CHECK(allocated > 0);
}
