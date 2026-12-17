#include "bridge-text-store.hxx"
#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "render-canvas.hxx"
#include "runtime/bridge/bridge.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtimeBridgePaintFonts.hxx"
#include "scene/scene.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <utility>

namespace
{
using nacar::bridge::Bridge;
using nacar::bridge::CreateParams;
using nacar::frame::DisplayListBuilder;
using nacar::frame::paintFull;
using nacar::render_test::makeCanvas;
using nacar::render_test::pixelAt;
using nacar::render_test::PixelAtSpec;
using nacar::render_test::targetOf;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::vm::Machine;

constexpr auto CANVAS_SIZE = std::uint32_t{8};
constexpr auto VIEWPORT = Viewport{.width = 8.0F, .height = 8.0F};
constexpr auto RED = std::array<std::uint8_t, 4>{255, 0, 0, 255};
constexpr auto CLEAR = std::array<std::uint8_t, 4>{0, 0, 0, 0};

constexpr std::string_view PAINT_SOURCE = R"(export component Paint {
    Item {
        width: 8dp
        height: 8dp
        Rect {
            x: 2dp
            y: 1dp
            width: 4dp
            height: 3dp
            color: #FF0000FF
        }
    }
}
)";

std::unique_ptr<Machine> loadText(std::string_view source)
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
}

TEST_CASE("a Rect inside an Item paints its colour inside its frame and "
          "nothing outside it",
          "[runtime-bridge][paint]")
{
  auto machine = loadText(PAINT_SOURCE);
  auto scene = Scene::create();
  REQUIRE(scene.has_value());
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgePaintFonts());
  const auto bridge = Bridge::create(
      CreateParams{.machine = *machine, .scene = *scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene->update(VIEWPORT).has_value());

  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(*scene, VIEWPORT).has_value());
  auto canvas = makeCanvas(CANVAS_SIZE, CANVAS_SIZE);
  REQUIRE(paintFull(builder.list(), targetOf(canvas)).has_value());

  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 2, .y = 1}) == RED);
  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 5, .y = 3}) == RED);
  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 6, .y = 1}) == CLEAR);
  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 1, .y = 1}) == CLEAR);
  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 2, .y = 4}) == CLEAR);
  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}) == CLEAR);
  CHECK(pixelAt(PixelAtSpec{.canvas = canvas, .x = 7, .y = 7}) == CLEAR);
}
