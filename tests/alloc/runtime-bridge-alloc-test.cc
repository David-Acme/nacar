#include "allocation-counter.hxx"
#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/bridge/bridge.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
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
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::vm::Machine;

constexpr auto RECT_COUNT = std::size_t{1000};
constexpr auto WARM_UP_FRAMES = std::size_t{10};
constexpr auto FRAMES = std::size_t{200};
constexpr auto VIEWPORT = Viewport{.width = 800.0F, .height = 600.0F};
constexpr auto AMOUNT_LOCAL = std::size_t{5};
constexpr auto MICRO_PER_DP = std::int64_t{1000000};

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

std::size_t frame(Machine& machine, Bridge& bridge, std::int64_t step,
                  std::size_t& allocated)
{
  auto failures = std::size_t{0};
  if (!machine.begin().has_value()) {
    ++failures;
  }
  if (!machine
           .writeLength(static_cast<std::uint32_t>(amountSlot(machine)),
                        step * MICRO_PER_DP)
           .has_value()) {
    ++failures;
  }
  const auto committed = machine.commit();
  if (!committed.has_value()) {
    return failures + 1;
  }
  const auto before = nacar::test::allocationCount();
  const auto applied = bridge.apply(*committed);
  allocated += nacar::test::allocationCount() - before;
  if (!applied.has_value()) {
    ++failures;
  }
  return failures;
}
}

TEST_CASE("applying a frame's changed slots allocates nothing after warm-up",
          "[runtime-bridge][alloc]")
{
  auto machine = load(manyRects());
  auto scene = Scene::create();
  REQUIRE(scene.has_value());
  auto bridge = Bridge::create(*machine, *scene);
  REQUIRE(bridge.has_value());
  REQUIRE(scene->update(VIEWPORT).has_value());

  auto warmAllocated = std::size_t{0};
  for (auto step = std::size_t{0}; step < WARM_UP_FRAMES; ++step) {
    static_cast<void>(frame(*machine, *bridge, static_cast<std::int64_t>(step),
                            warmAllocated));
  }

  auto failures = std::size_t{0};
  auto allocated = std::size_t{0};
  for (auto step = std::size_t{0}; step < FRAMES; ++step) {
    failures +=
        frame(*machine, *bridge,
              static_cast<std::int64_t>(step + WARM_UP_FRAMES), allocated);
  }

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE(
    "the allocation counter sees an allocation inside the measured window",
    "[runtime-bridge][alloc]")
{
  const auto before = nacar::test::allocationCount();
  auto probe = std::make_unique<std::uint64_t>(7);
  const auto allocated = nacar::test::allocationCount() - before;
  CHECK(*probe == 7);
  CHECK(allocated > 0);
}
