#include "allocation-counter.hxx"
#include "frame-text-fixtures.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "frame/text-store.hxx"
#include "frameTextAllocFonts.hxx"
#include "render-canvas.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/style.hxx>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::frame::RegionPaint;
using nacar::frame::RepaintInput;
using nacar::render::PixelRect;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::test::bindText;
using nacar::test::makeTextTwin;
using nacar::test::primeTextTwin;
using nacar::test::setTextOf;
using nacar::test::TextTwin;
using nacar::test::TWIN_HEIGHT;
using nacar::test::TWIN_VIEWPORT;
using nacar::test::TWIN_WIDTH;

constexpr auto SANS_FILE = std::string_view{"nacar-test-sans.ttf"};
constexpr auto RESOURCE = std::uint32_t{1};
constexpr auto SIZE_DP = 14.0F;
constexpr auto HOLA = std::string_view{"Hola, mundo"};
constexpr auto ADIOS = std::string_view{"Adios, mundo"};
constexpr auto COLD = std::string_view{"ZXQJKW ZXQJKW"};
constexpr auto WARM_ROUNDS = std::size_t{20};
constexpr auto ROUNDS = std::size_t{200};
constexpr auto COLD_STORE_BOUND = std::uint64_t{4};
constexpr auto COLD_FRAME_BOUND = std::uint64_t{8};
constexpr auto SURFACE = PixelRect{
    .x = 0,
    .y = 0,
    .width = static_cast<std::int32_t>(TWIN_WIDTH),
    .height = static_cast<std::int32_t>(TWIN_HEIGHT),
};

std::span<const std::byte> sansBytes()
{
  for (const auto& file : nacar::test::frameTextAllocFonts()) {
    if (file.name == SANS_FILE) {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

nacar::Length points(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

NodeHandle addText(TextTwin& twin)
{
  auto created = twin.incremental.createNode(NodeKind::text);
  REQUIRE(created.has_value());
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(4.0F);
  style.inset.top = points(4.0F);
  REQUIRE(twin.incremental.setStyle(*created, style).has_value());
  REQUIRE(twin.incremental.appendChild(twin.incremental.root(), *created)
              .has_value());
  bindText(nacar::test::TextBinding{.tree = twin.incremental,
                                    .node = *created,
                                    .store = *twin.store,
                                    .resource = RESOURCE});
  REQUIRE(twin.incremental
              .setFill(*created,
                       Color{.red = 10, .green = 10, .blue = 10, .alpha = 255})
              .has_value());
  return *created;
}

void paintFrame(TextTwin& twin, std::vector<PixelRect>& rects)
{
  const auto damage = twin.incremental.update(TWIN_VIEWPORT);
  REQUIRE(damage.has_value());
  nacar::frame::repaintRects(RepaintInput{.damage = *damage,
                                          .surface = SURFACE},
                             rects);
  REQUIRE(twin.builder.build(twin.incremental, TWIN_VIEWPORT).has_value());
  REQUIRE(nacar::frame::paintRegions(
              RegionPaint{
                  .list = twin.builder.list(),
                  .target = nacar::render_test::targetOf(twin.partial),
                  .regions = rects,
              })
              .has_value());
}
}

TEST_CASE("the allocation counter sees a heap allocation in this binary",
          "[frame][text][alloc]")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::make_unique<std::uint64_t>(1U);
  const std::uint64_t* volatile sink = block.get();

  CHECK(nacar::test::allocationCount() - before >= 1U);
  CHECK(sink == block.get());
}

TEST_CASE("repainting unchanged text allocates nothing", "[frame][text][alloc]")
{
  auto twin = makeTextTwin(sansBytes());
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = HOLA});
  static_cast<void>(addText(twin));
  primeTextTwin(twin);
  const auto regions = std::vector<PixelRect>{SURFACE};
  const auto repaint = [&] {
    REQUIRE(twin.builder.build(twin.incremental, TWIN_VIEWPORT).has_value());
    REQUIRE(nacar::frame::paintRegions(
                RegionPaint{
                    .list = twin.builder.list(),
                    .target = nacar::render_test::targetOf(twin.partial),
                    .regions = regions,
                })
                .has_value());
  };
  for (auto round = std::size_t{0}; round < WARM_ROUNDS; ++round) {
    repaint();
  }

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    repaint();
  }
  const auto allocated = nacar::test::allocationCount() - before;
  CHECK(twin.builder.counters().text == 1U);
  CHECK(allocated == 0U);
}

TEST_CASE("a colour change of a text node allocates nothing",
          "[frame][text][alloc]")
{
  auto twin = makeTextTwin(sansBytes());
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = HOLA});
  const auto node = addText(twin);
  primeTextTwin(twin);
  auto rects = std::vector<PixelRect>{};
  const auto frame = [&](std::uint8_t red) {
    REQUIRE(
        twin.incremental
            .setFill(node,
                     Color{.red = red, .green = 10, .blue = 10, .alpha = 255})
            .has_value());
    paintFrame(twin, rects);
  };
  for (auto round = std::size_t{0}; round < WARM_ROUNDS; ++round) {
    frame(static_cast<std::uint8_t>(round % 200U));
  }

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    frame(static_cast<std::uint8_t>(round % 200U));
  }
  const auto allocated = nacar::test::allocationCount() - before;
  CHECK(twin.builder.counters().text == 1U);
  CHECK(allocated == 0U);
}

TEST_CASE("a text change whose glyphs are cached allocates nothing",
          "[frame][text][alloc]")
{
  auto twin = makeTextTwin(sansBytes());
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = HOLA});
  const auto node = addText(twin);
  primeTextTwin(twin);
  auto rects = std::vector<PixelRect>{};
  const auto change = [&](std::size_t round) {
    setTextOf(*twin.store,
              nacar::frame::TextSpec{.resource = RESOURCE,
                                     .font = 0U,
                                     .sizeDp = SIZE_DP,
                                     .text = round % 2U == 0U ? HOLA : ADIOS});
    REQUIRE(twin.incremental.setResource(node, RESOURCE).has_value());
    paintFrame(twin, rects);
  };
  for (auto round = std::size_t{0}; round < WARM_ROUNDS; ++round) {
    change(round);
  }

  const auto before = nacar::test::allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    change(round);
  }
  const auto allocated = nacar::test::allocationCount() - before;
  CHECK(allocated == 0U);
}

TEST_CASE("a text change that rasterizes new glyphs allocates a bounded "
          "amount, then nothing",
          "[frame][text][alloc]")
{
  auto twin = makeTextTwin(sansBytes());
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = HOLA});
  const auto node = addText(twin);
  primeTextTwin(twin);
  auto rects = std::vector<PixelRect>{};
  for (auto round = std::size_t{0}; round < WARM_ROUNDS; ++round) {
    setTextOf(*twin.store,
              nacar::frame::TextSpec{.resource = RESOURCE,
                                     .font = 0U,
                                     .sizeDp = SIZE_DP,
                                     .text = round % 2U == 0U ? HOLA : ADIOS});
    REQUIRE(twin.incremental.setResource(node, RESOURCE).has_value());
    paintFrame(twin, rects);
  }

  const auto storeBefore = nacar::test::allocationCount();
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = COLD});
  const auto storeAllocated = nacar::test::allocationCount() - storeBefore;
  const auto frameBefore = nacar::test::allocationCount();
  REQUIRE(twin.incremental.setResource(node, RESOURCE).has_value());
  paintFrame(twin, rects);
  const auto frameAllocated = nacar::test::allocationCount() - frameBefore;
  const auto repeatBefore = nacar::test::allocationCount();
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = COLD});
  REQUIRE(twin.incremental.setResource(node, RESOURCE).has_value());
  paintFrame(twin, rects);
  const auto repeatAllocated = nacar::test::allocationCount() - repeatBefore;
  CHECK(storeAllocated <= COLD_STORE_BOUND);
  CHECK(frameAllocated <= COLD_FRAME_BOUND);
  CHECK(repeatAllocated == 0U);
}

TEST_CASE("removing a text node releases its binding without allocating more "
          "than removing a rect",
          "[frame][text][alloc]")
{
  auto store = nacar::test::makeStore();
  const auto font = nacar::test::addFont(*store, sansBytes());
  auto created = nacar::scene::Scene::create();
  REQUIRE(created.has_value());
  auto scene = std::move(*created);
  scene.setResourceRelease(store->releaseOf());
  const auto textRemoval = [&](std::uint32_t resource) {
    auto node = scene.createNode(nacar::scene::NodeKind::text);
    REQUIRE(node.has_value());
    REQUIRE(scene.appendChild(scene.root(), *node).has_value());
    setTextOf(*store, nacar::frame::TextSpec{.resource = resource,
                                             .font = font,
                                             .sizeDp = SIZE_DP,
                                             .text = HOLA});
    bindText(nacar::test::TextBinding{.tree = scene,
                                      .node = *node,
                                      .store = *store,
                                      .resource = resource});
    const auto before = nacar::test::allocationCount();
    REQUIRE(scene.removeSubtree(*node).has_value());
    return nacar::test::allocationCount() - before;
  };
  const auto rectRemoval = [&] {
    auto node = scene.createNode(nacar::scene::NodeKind::rect);
    REQUIRE(node.has_value());
    REQUIRE(scene.appendChild(scene.root(), *node).has_value());
    const auto before = nacar::test::allocationCount();
    REQUIRE(scene.removeSubtree(*node).has_value());
    return nacar::test::allocationCount() - before;
  };
  for (auto round = std::uint32_t{0}; round < WARM_ROUNDS; ++round) {
    static_cast<void>(textRemoval(round + 1U));
    static_cast<void>(rectRemoval());
  }

  const auto text = textRemoval(WARM_ROUNDS + 1U);
  const auto rect = rectRemoval();
  CHECK(store->bindingCount() == 0U);
  CHECK(text == rect);
}
