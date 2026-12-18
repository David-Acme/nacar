#include "allocation-counter.hxx"
#include "app/frame-loop.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <nacar/layout/style.hxx>
#include <utility>

namespace
{
using nacar::app::FrameLoop;
using nacar::app::FrameLoopDesc;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
using nacar::platform::WindowDesc;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using Clock = std::chrono::steady_clock;

constexpr auto WIDTH = 64.0;
constexpr auto HEIGHT = 48.0;
constexpr auto WARM_UP_FRAMES = std::uint64_t{8};
constexpr auto STEADY_FRAMES = std::uint64_t{200};
constexpr auto PRESENT_DEADLINE = std::chrono::seconds{10};
constexpr auto PUMP_SLICE = std::chrono::milliseconds{100};

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

NodeHandle addFullRect(Scene& scene, Color fill)
{
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(0.0F);
  style.inset.top = points(0.0F);
  style.width = points(static_cast<float>(WIDTH));
  style.height = points(static_cast<float>(HEIGHT));
  auto node = scene.createNode(NodeKind::rect);
  REQUIRE(node.has_value());
  REQUIRE(scene.setStyle(*node, style).has_value());
  REQUIRE(scene.appendChild(scene.root(), *node).has_value());
  REQUIRE(scene.setFill(*node, fill).has_value());
  return *node;
}

void pumpUntilPresented(FrameLoop& loop, std::uint64_t presented)
{
  const auto deadline = Clock::now() + PRESENT_DEADLINE;
  while (loop.counters().framesPresented < presented) {
    REQUIRE(Clock::now() < deadline);
    REQUIRE(loop.pumpFor(PUMP_SLICE).has_value());
  }
}

Color colorFor(std::uint64_t step)
{
  return Color{.red = static_cast<std::uint8_t>(step % 250U),
               .green = 40,
               .blue = 90,
               .alpha = 255};
}
}

TEST_CASE("the allocation counter sees a heap allocation in this binary",
          "[app][alloc]")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(nacar::test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE("steady frames through the frame loop allocate nothing",
          "[app][alloc]")
{
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  REQUIRE(started.has_value());
  auto platform = std::move(started.value());
  auto window = platform.createWindow(WindowDesc{.title = "alloc",
                                                 .width = WIDTH,
                                                 .height = HEIGHT,
                                                 .resizable = true,
                                                 .hidden = true});
  REQUIRE(window.has_value());
  auto created = Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  const auto node = addFullRect(scene, colorFor(0));
  auto loop = FrameLoop::create(FrameLoopDesc{
      .platform = platform,
      .window = *window,
      .scene = scene,
      .beforeRaster = {},
  });
  REQUIRE(loop.has_value());
  pumpUntilPresented(**loop, 1);
  const auto base = (*loop)->counters().framesPresented;

  auto step = std::uint64_t{1};
  for (; step <= WARM_UP_FRAMES; ++step) {
    REQUIRE(scene.setFill(node, colorFor(step)).has_value());
    pumpUntilPresented(**loop, base + step);
  }

  const auto before = nacar::test::allocationCount();
  for (auto frame = std::uint64_t{0}; frame < STEADY_FRAMES; ++frame, ++step) {
    REQUIRE(scene.setFill(node, colorFor(step)).has_value());
    pumpUntilPresented(**loop, base + step);
  }
  const auto allocated = nacar::test::allocationCount() - before;
  WARN("allocations during steady frames: " << allocated << " over "
                                            << STEADY_FRAMES << " frames");
  CHECK((*loop)->counters().framesPresented >=
        base + WARM_UP_FRAMES + STEADY_FRAMES);
  CHECK(allocated == 0U);
}
