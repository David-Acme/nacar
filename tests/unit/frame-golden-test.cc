#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "frameGoldenFiles.hxx"
#include "render-canvas.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
namespace support = nacar::render_test;
using nacar::frame::DisplayListBuilder;
using nacar::frame::paintFull;
using nacar::frame::paintRegions;
using nacar::frame::RegionPaint;
using nacar::frame::RepaintInput;
using nacar::frame::repaintRects;
using nacar::render::PixelRect;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr std::uint32_t WIDTH = 48;
constexpr std::uint32_t HEIGHT = 32;
constexpr auto VIEWPORT = Viewport{.width = 48.0F, .height = 32.0F};
constexpr const char* UPDATE_VARIABLE = "NACAR_FRAME_UPDATE_GOLDENS";

struct Stage
{
  Scene scene;
  std::vector<NodeHandle> nodes;
};

nacar::Style boxStyle(nacar::Frame box)
{
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.x};
  style.inset.top =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.y};
  style.width =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.width};
  style.height =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = box.height};
  return style;
}

nacar::Style sizeStyle(float width, float height)
{
  auto style = nacar::Style{};
  style.width =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = width};
  style.height =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = height};
  return style;
}

struct NodeSpec
{
  NodeHandle parent{};
  NodeKind kind = NodeKind::rect;
  nacar::Style style{};
};

struct Rgb
{
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
};

NodeHandle add(Scene& scene, const NodeSpec& spec)
{
  auto created = scene.createNode(spec.kind);
  REQUIRE(created.has_value());
  REQUIRE(scene.setStyle(*created, spec.style).has_value());
  REQUIRE(scene.appendChild(spec.parent, *created).has_value());
  return *created;
}

Color opaque(Rgb rgb)
{
  return Color{.red = rgb.red,
               .green = rgb.green,
               .blue = rgb.blue,
               .alpha = 255};
}

Stage colourStage()
{
  auto stage = Stage{.scene = std::move(*Scene::create()), .nodes = {}};
  auto& scene = stage.scene;
  const auto a =
      add(scene, NodeSpec{.parent = scene.root(),
                          .kind = NodeKind::rect,
                          .style = boxStyle(
                              {.x = 4, .y = 4, .width = 20, .height = 12})});
  const auto b =
      add(scene, NodeSpec{.parent = scene.root(),
                          .kind = NodeKind::rect,
                          .style = boxStyle(
                              {.x = 12, .y = 8, .width = 20, .height = 12})});
  REQUIRE(scene.setFill(a, opaque(Rgb{.red = 200, .green = 60, .blue = 30}))
              .has_value());
  REQUIRE(
      scene.setFill(b, Color{.red = 20, .green = 40, .blue = 200, .alpha = 160})
          .has_value());
  stage.nodes = {a, b};
  return stage;
}

void colourChange(Stage& stage)
{
  REQUIRE(stage.scene
              .setFill(stage.nodes[0],
                       Color{.red = 30, .green = 200, .blue = 60, .alpha = 128})
              .has_value());
}

void moveChange(Stage& stage)
{
  REQUIRE(stage.scene
              .setStyle(stage.nodes[0],
                        boxStyle({.x = 22, .y = 14, .width = 20, .height = 12}))
              .has_value());
}

void reorderChange(Stage& stage)
{
  REQUIRE(stage.scene.reparent(stage.nodes[0], stage.scene.root()).has_value());
}

Stage resizeStage()
{
  auto stage = Stage{.scene = std::move(*Scene::create()), .nodes = {}};
  auto& scene = stage.scene;
  auto row = nacar::Style{};
  row.positionType = nacar::PositionType::absolute;
  row.flexDirection = nacar::FlexDirection::row;
  row.inset.left =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = 2.0F};
  row.inset.top =
      nacar::Length{.unit = nacar::LengthUnit::points, .value = 3.0F};
  row.width = nacar::Length{.unit = nacar::LengthUnit::points, .value = 44.0F};
  row.height = nacar::Length{.unit = nacar::LengthUnit::points, .value = 20.0F};
  const auto container = add(scene, NodeSpec{.parent = scene.root(),
                                             .kind = NodeKind::group,
                                             .style = row});
  const auto first = add(scene, NodeSpec{.parent = container,
                                         .kind = NodeKind::rect,
                                         .style = sizeStyle(8.0F, 10.0F)});
  const auto second = add(scene, NodeSpec{.parent = container,
                                          .kind = NodeKind::rect,
                                          .style = sizeStyle(8.0F, 10.0F)});
  const auto third = add(scene, NodeSpec{.parent = container,
                                         .kind = NodeKind::rect,
                                         .style = sizeStyle(8.0F, 10.0F)});
  REQUIRE(scene.setFill(first, opaque(Rgb{.red = 220, .green = 40, .blue = 40}))
              .has_value());
  REQUIRE(
      scene.setFill(second, opaque(Rgb{.red = 40, .green = 220, .blue = 40}))
          .has_value());
  REQUIRE(scene
              .setFill(third,
                       Color{.red = 40, .green = 40, .blue = 220, .alpha = 200})
              .has_value());
  stage.nodes = {first, second, third};
  return stage;
}

void resizeChange(Stage& stage)
{
  REQUIRE(stage.scene.setStyle(stage.nodes[0], sizeStyle(16.0F, 10.0F))
              .has_value());
}

Stage removalStage()
{
  auto stage = Stage{.scene = std::move(*Scene::create()), .nodes = {}};
  auto& scene = stage.scene;
  const auto under =
      add(scene, NodeSpec{.parent = scene.root(),
                          .kind = NodeKind::rect,
                          .style = boxStyle(
                              {.x = 4, .y = 4, .width = 24, .height = 16})});
  const auto over =
      add(scene, NodeSpec{.parent = scene.root(),
                          .kind = NodeKind::rect,
                          .style = boxStyle(
                              {.x = 14, .y = 10, .width = 24, .height = 16})});
  REQUIRE(scene.setFill(under, opaque(Rgb{.red = 250, .green = 200, .blue = 0}))
              .has_value());
  REQUIRE(scene
              .setFill(over,
                       Color{.red = 0, .green = 60, .blue = 160, .alpha = 190})
              .has_value());
  stage.nodes = {under, over};
  return stage;
}

void removalChange(Stage& stage)
{
  REQUIRE(stage.scene.removeSubtree(stage.nodes[1]).has_value());
}

Stage clipStage()
{
  auto stage = Stage{.scene = std::move(*Scene::create()), .nodes = {}};
  auto& scene = stage.scene;
  const auto parent =
      add(scene, NodeSpec{.parent = scene.root(),
                          .kind = NodeKind::group,
                          .style = boxStyle(
                              {.x = 6, .y = 6, .width = 20, .height = 14})});
  REQUIRE(scene.setClipsChildren(parent, true).has_value());
  const auto child =
      add(scene, NodeSpec{.parent = parent,
                          .kind = NodeKind::rect,
                          .style = boxStyle(
                              {.x = 2, .y = 2, .width = 30, .height = 20})});
  REQUIRE(scene.setFill(child, opaque(Rgb{.red = 200, .green = 30, .blue = 30}))
              .has_value());
  stage.nodes = {parent, child};
  return stage;
}

void clipChange(Stage& stage)
{
  REQUIRE(stage.scene
              .setFill(stage.nodes[1],
                       Color{.red = 30, .green = 220, .blue = 90, .alpha = 170})
              .has_value());
}

struct Scenario
{
  std::string_view name;
  Stage (*build)();
  void (*change)(Stage&);
};

const auto SCENARIOS = std::array<Scenario, 6>{
    Scenario{.name = "frame-colour.rgba",
             .build = colourStage,
             .change = colourChange},
    Scenario{.name = "frame-move.rgba",
             .build = colourStage,
             .change = moveChange},
    Scenario{.name = "frame-resize.rgba",
             .build = resizeStage,
             .change = resizeChange},
    Scenario{.name = "frame-removal.rgba",
             .build = removalStage,
             .change = removalChange},
    Scenario{.name = "frame-clip.rgba",
             .build = clipStage,
             .change = clipChange},
    Scenario{.name = "frame-reorder.rgba",
             .build = colourStage,
             .change = reorderChange},
};

struct Outcome
{
  std::vector<std::byte> partial;
  std::vector<std::byte> full;
  std::size_t repaintPixels = 0;
};

Outcome runScenario(const Scenario& scenario)
{
  auto stage = scenario.build();
  REQUIRE(stage.scene.update(VIEWPORT).has_value());
  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(stage.scene, VIEWPORT).has_value());
  auto partial = support::makeCanvas(WIDTH, HEIGHT);
  REQUIRE(paintFull(builder.list(), support::targetOf(partial)).has_value());

  scenario.change(stage);
  const auto damage = stage.scene.update(VIEWPORT);
  REQUIRE(damage.has_value());
  const auto surface = PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(WIDTH),
      .height = static_cast<std::int32_t>(HEIGHT),
  };
  auto rects = std::vector<PixelRect>{};
  repaintRects(RepaintInput{.damage = *damage, .surface = surface}, rects);
  REQUIRE(builder.build(stage.scene, VIEWPORT).has_value());
  REQUIRE(paintRegions(RegionPaint{.list = builder.list(),
                                   .target = support::targetOf(partial),
                                   .regions = rects})
              .has_value());

  auto full = support::makeCanvas(WIDTH, HEIGHT);
  REQUIRE(paintFull(builder.list(), support::targetOf(full)).has_value());

  auto area = std::size_t{0};
  for (const auto& rect : rects) {
    area += static_cast<std::size_t>(rect.width) *
            static_cast<std::size_t>(rect.height);
  }
  return Outcome{.partial = partial.pixels,
                 .full = full.pixels,
                 .repaintPixels = area};
}

std::span<const std::uint8_t> goldenBytes(std::string_view name)
{
  for (const auto& file : nacar::test::frameGoldenFiles()) {
    if (file.name == name) {
      return file.bytes;
    }
  }
  return {};
}

bool matchesGolden(std::span<const std::uint8_t> expected,
                   const std::vector<std::byte>& actual)
{
  return expected.size() == actual.size() &&
         std::equal(expected.begin(), expected.end(), actual.begin(),
                    [](std::uint8_t golden, std::byte pixel) {
                      return golden == std::to_integer<std::uint8_t>(pixel);
                    });
}

void writeImage(const std::filesystem::path& file,
                const std::vector<std::byte>& pixels)
{
  auto bytes = std::vector<char>(pixels.size());
  std::ranges::transform(pixels, bytes.begin(), [](std::byte value) {
    return static_cast<char>(value);
  });
  auto stream = std::ofstream{file, std::ios::binary | std::ios::trunc};
  stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

TEST_CASE("a partial repaint after each change matches the full repaint byte "
          "for byte, in six scenarios",
          "[frame][golden]")
{
  for (const auto& scenario : SCENARIOS) {
    INFO("scenario " << scenario.name);
    const auto outcome = runScenario(scenario);
    CHECK(outcome.partial == outcome.full);
    CHECK(outcome.repaintPixels < static_cast<std::size_t>(WIDTH) * HEIGHT);
    CHECK(outcome.repaintPixels > 0U);
  }
}

struct PixelOfSpec
{
  const std::vector<std::byte>& pixels;
  std::uint32_t x = 0;
  std::uint32_t y = 0;
};

std::array<std::uint8_t, 4> pixelOf(PixelOfSpec spec)
{
  const auto [pixels, x, y] = spec;
  const auto offset = (static_cast<std::size_t>(y) * WIDTH + x) * 4U;
  return std::array<std::uint8_t, 4>{
      std::to_integer<std::uint8_t>(pixels[offset]),
      std::to_integer<std::uint8_t>(pixels[offset + 1U]),
      std::to_integer<std::uint8_t>(pixels[offset + 2U]),
      std::to_integer<std::uint8_t>(pixels[offset + 3U]),
  };
}

TEST_CASE("changed pixels hold the values the renderer gives for the new "
          "paint, checked by hand",
          "[frame][golden]")
{
  const auto colour = runScenario(SCENARIOS[0]);
  CHECK(pixelOf(PixelOfSpec{.pixels = colour.full, .x = 6, .y = 6}) ==
        std::array<std::uint8_t, 4>{15, 100, 30, 128});
  const auto removal = runScenario(SCENARIOS[3]);
  CHECK(pixelOf(PixelOfSpec{.pixels = removal.full, .x = 20, .y = 12}) ==
        std::array<std::uint8_t, 4>{250, 200, 0, 255});
  CHECK(pixelOf(PixelOfSpec{.pixels = removal.partial, .x = 20, .y = 12}) ==
        std::array<std::uint8_t, 4>{250, 200, 0, 255});
}

TEST_CASE("every frame scenario's full repaint matches its embedded golden",
          "[frame][golden]")
{
  const auto updateDirectory = std::getenv(UPDATE_VARIABLE);
  for (const auto& scenario : SCENARIOS) {
    INFO("golden " << scenario.name);
    const auto outcome = runScenario(scenario);
    if (updateDirectory != nullptr) {
      writeImage(std::filesystem::path{updateDirectory} /
                     std::string{scenario.name},
                 outcome.full);
      continue;
    }
    CHECK(goldenBytes(scenario.name).size() ==
          static_cast<std::size_t>(WIDTH) * HEIGHT * 4U);
    if (!matchesGolden(goldenBytes(scenario.name), outcome.full)) {
      FAIL("golden " << scenario.name << " differs from the full repaint");
    }
  }
}
}
