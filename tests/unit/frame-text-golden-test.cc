#include "frame-text-fixtures.hxx"
#include "frame-text-unit-fonts.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/text-store.hxx"
#include "frameTextGoldenFiles.hxx"
#include "render-canvas.hxx"
#include "scene/scene.hxx"

#include <algorithm>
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
using nacar::frame::TextStore;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::test::addFont;
using nacar::test::bindText;
using nacar::test::frameTextFontBytes;
using nacar::test::makeStore;
using nacar::test::setTextOf;
using support::Canvas;

constexpr auto SANS_FILE = std::string_view{"nacar-test-sans.ttf"};
constexpr auto BIDI_FILE = std::string_view{"nacar-test-bidi.ttf"};
constexpr auto HOLA_TEXT = std::string_view{"Hola, mundo"};
constexpr auto BIDI_TEXT =
    std::string_view{"abc \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D 123"};
constexpr auto SIZE_DP = 16.0F;
constexpr auto RESOURCE = std::uint32_t{1};
constexpr auto HOLA_WIDTH = std::uint32_t{96};
constexpr auto HOLA_HEIGHT = std::uint32_t{28};
constexpr auto CLIP_WIDTH = std::uint32_t{64};
constexpr auto CLIP_HEIGHT = std::uint32_t{28};
constexpr auto CLIP_BOX =
    nacar::Frame{.x = 4.0F, .y = 4.0F, .width = 40.0F, .height = 14.0F};
constexpr const char* UPDATE_VARIABLE = "NACAR_FRAME_UPDATE_GOLDENS";

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

NodeHandle textNode(Scene& scene, NodeHandle parent)
{
  auto created = scene.createNode(NodeKind::text);
  REQUIRE(created.has_value());
  auto style = nacar::Style{};
  style.alignSelf = nacar::Align::flexStart;
  REQUIRE(scene.setStyle(*created, style).has_value());
  REQUIRE(scene.appendChild(parent, *created).has_value());
  return *created;
}

struct PaintRequest
{
  Scene& scene;
  TextStore& store;
  Viewport viewport;
  std::uint32_t width{};
  std::uint32_t height{};
};

Canvas paintOnce(const PaintRequest& request)
{
  const auto& [scene, store, viewport, width, height] = request;
  REQUIRE(scene.update(viewport).has_value());
  auto builder = DisplayListBuilder{&store};
  REQUIRE(builder.build(scene, viewport).has_value());
  REQUIRE(builder.counters().text == 1U);
  auto canvas = support::makeCanvas(width, height);
  REQUIRE(paintFull(builder.list(), support::targetOf(canvas)).has_value());
  return canvas;
}

Canvas holaCanvas(TextStore& store)
{
  auto scene = makeScene();
  auto container = scene.createNode(NodeKind::group);
  REQUIRE(container.has_value());
  REQUIRE(scene
              .setStyle(*container,
                        nacar::test::absoluteBox(nacar::Frame{.x = 4.0F,
                                                              .y = 4.0F,
                                                              .width = 88.0F,
                                                              .height = 20.0F}))
              .has_value());
  REQUIRE(scene.appendChild(scene.root(), *container).has_value());
  const auto text = textNode(scene, *container);
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = text,
                                    .store = store,
                                    .resource = RESOURCE});
  REQUIRE(scene
              .setFill(text,
                       Color{.red = 20, .green = 20, .blue = 20, .alpha = 255})
              .has_value());
  return paintOnce(
      PaintRequest{.scene = scene,
                   .store = store,
                   .viewport =
                       Viewport{.width = static_cast<float>(HOLA_WIDTH),
                                .height = static_cast<float>(HOLA_HEIGHT)},
                   .width = HOLA_WIDTH,
                   .height = HOLA_HEIGHT});
}

Canvas bidiCanvas(TextStore& store)
{
  auto scene = makeScene();
  const auto text = textNode(scene, scene.root());
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = text,
                                    .store = store,
                                    .resource = RESOURCE});
  REQUIRE(
      scene
          .setFill(text, Color{.red = 0, .green = 0, .blue = 160, .alpha = 255})
          .has_value());
  return paintOnce(
      PaintRequest{.scene = scene,
                   .store = store,
                   .viewport =
                       Viewport{.width = static_cast<float>(HOLA_WIDTH),
                                .height = static_cast<float>(HOLA_HEIGHT)},
                   .width = HOLA_WIDTH,
                   .height = HOLA_HEIGHT});
}

Canvas clippedCanvas(TextStore& store)
{
  auto scene = makeScene();
  auto container = scene.createNode(NodeKind::group);
  REQUIRE(container.has_value());
  REQUIRE(scene.setStyle(*container, nacar::test::absoluteBox(CLIP_BOX))
              .has_value());
  REQUIRE(scene.setClipsChildren(*container, true).has_value());
  REQUIRE(scene.appendChild(scene.root(), *container).has_value());
  const auto text = textNode(scene, *container);
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = text,
                                    .store = store,
                                    .resource = RESOURCE});
  REQUIRE(scene
              .setFill(text,
                       Color{.red = 200, .green = 30, .blue = 30, .alpha = 255})
              .has_value());
  return paintOnce(
      PaintRequest{.scene = scene,
                   .store = store,
                   .viewport =
                       Viewport{.width = static_cast<float>(CLIP_WIDTH),
                                .height = static_cast<float>(CLIP_HEIGHT)},
                   .width = CLIP_WIDTH,
                   .height = CLIP_HEIGHT});
}

std::span<const std::uint8_t> goldenBytes(std::string_view name)
{
  for (const auto& file : nacar::test::frameTextGoldenFiles()) {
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

std::size_t inkPixels(const Canvas& canvas)
{
  auto count = std::size_t{0};
  for (auto offset = std::size_t{3}; offset < canvas.pixels.size();
       offset += 4U) {
    if (std::to_integer<std::uint8_t>(canvas.pixels[offset]) != 0U) {
      count += 1U;
    }
  }
  return count;
}

void checkGolden(std::string_view name, const Canvas& canvas)
{
  const auto updateDirectory = std::getenv(UPDATE_VARIABLE);
  if (updateDirectory != nullptr) {
    writeImage(std::filesystem::path{updateDirectory} / std::string{name},
               canvas.pixels);
    return;
  }
  INFO("golden " << name);
  CHECK(goldenBytes(name).size() == canvas.pixels.size());
  CHECK(matchesGolden(goldenBytes(name), canvas.pixels));
}
}

TEST_CASE("Hola, mundo paints the same pixels as its golden, at 1x on the CPU",
          "[frame][text][golden]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA_TEXT});
  const auto canvas = holaCanvas(*store);
  CHECK(inkPixels(canvas) > 0U);
  checkGolden("frame-text-hola.rgba", canvas);
}

TEST_CASE(
    "a bidi line paints the same pixels as its golden, with the bidi font",
    "[frame][text][golden]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(BIDI_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = BIDI_TEXT});
  const auto canvas = bidiCanvas(*store);
  CHECK(inkPixels(canvas) > 0U);
  checkGolden("frame-text-bidi.rgba", canvas);
}

TEST_CASE("a clipped text node paints only inside its clip and matches its "
          "golden",
          "[frame][text][golden]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA_TEXT});
  const auto canvas = clippedCanvas(*store);
  CHECK(inkPixels(canvas) > 0U);
  auto leaked = std::size_t{0};
  for (auto y = std::uint32_t{0}; y < CLIP_HEIGHT; ++y) {
    for (auto x = std::uint32_t{0}; x < CLIP_WIDTH; ++x) {
      const auto inside = static_cast<float>(x) >= CLIP_BOX.x &&
                          static_cast<float>(x) < CLIP_BOX.x + CLIP_BOX.width &&
                          static_cast<float>(y) >= CLIP_BOX.y &&
                          static_cast<float>(y) < CLIP_BOX.y + CLIP_BOX.height;
      if (!inside && support::pixelAt(support::PixelAtSpec{.canvas = canvas,
                                                           .x = x,
                                                           .y = y})[3] != 0U) {
        leaked += 1U;
      }
    }
  }
  CHECK(leaked == 0U);
  checkGolden("frame-text-clip.rgba", canvas);
}
