#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <utility>
#include <vector>

using nacar::render::Atlas;
using nacar::render::AtlasBitmap;
using nacar::render::AtlasConfig;
using nacar::render::AtlasLocation;
using nacar::render::AtlasPlotRef;
using nacar::render::AtlasUpload;
using nacar::render::DESKTOP_ATLAS_CONFIG;
using nacar::render::MOBILE_ATLAS_CONFIG;
using nacar::render::NO_PAGE;

namespace
{
constexpr std::uint32_t PLOT = 512;
constexpr std::uint32_t SMALL = 10;
constexpr std::uint32_t TALL = 256;
constexpr std::uint32_t DESKTOP_PLOTS = 64;
constexpr std::uint32_t MOBILE_PLOTS = 16;
constexpr std::uint8_t MARK_FIRST = 3;
constexpr std::uint8_t MARK_SECOND = 5;
constexpr std::uint8_t MARK_BIG = 9;
constexpr auto SINGLE_PLOT =
    AtlasConfig{.pageSize = 512, .maxPages = 1, .padding = 1, .plotSize = 512};
constexpr auto WRITE_ORDERS = std::array<std::array<std::size_t, 3>, 6>{
    {{0, 1, 2}, {0, 2, 1}, {1, 0, 2}, {1, 2, 0}, {2, 0, 1}, {2, 1, 0}}};

struct Size
{
  std::uint32_t width;
  std::uint32_t height;
};

struct TouchPlan
{
  Atlas& atlas;
  const std::vector<AtlasLocation>& placed;
  std::vector<std::size_t> skip;
};

Atlas makeAtlas(const AtlasConfig& config)
{
  auto atlas = Atlas::create(config);
  REQUIRE(atlas.has_value());
  return std::move(atlas).value();
}

AtlasLocation allocateOk(Atlas& atlas, Size size)
{
  auto location = atlas.allocate(size.width, size.height);
  REQUIRE(location.has_value());
  return location.value();
}

std::vector<AtlasLocation> fillPlots(Atlas& atlas, std::uint32_t count)
{
  auto placed = std::vector<AtlasLocation>{};
  for (auto index = std::uint32_t{0}; index < count; ++index) {
    placed.push_back(allocateOk(atlas, Size{.width = PLOT, .height = PLOT}));
  }
  return placed;
}

AtlasPlotRef evictedPlot(Atlas& atlas)
{
  const auto victim = atlas.evictLeastRecentlyUsedPlot();
  REQUIRE(victim.has_value());
  return victim.value_or(AtlasPlotRef{});
}

void expectFull(Atlas& atlas, Size size)
{
  const auto location = atlas.allocate(size.width, size.height);
  REQUIRE(!location.has_value());
  CHECK(nacar::is(location.error(), nacar::render_errors::ATLAS_FULL));
}

struct WriteOkSpec
{
  Atlas& atlas;
  const AtlasLocation& location;
  std::uint8_t value = 0;
};

void writeOk(WriteOkSpec spec)
{
  const auto [atlas, location, value] = spec;
  const auto pixels =
      std::vector<std::uint8_t>(static_cast<std::size_t>(location.width) *
                                    location.height,
                                value);
  const auto written =
      atlas.write(location,
                  AtlasBitmap{.pitch = location.width, .pixels = pixels});
  REQUIRE(written.has_value());
}

bool covers(const AtlasUpload& upload, const AtlasLocation& location)
{
  const auto left = location.x - upload.originX;
  const auto top = location.y - upload.originY;
  return upload.dirty.x <= left && upload.dirty.y <= top &&
         upload.dirty.x + upload.dirty.width >= left + location.width &&
         upload.dirty.y + upload.dirty.height >= top + location.height;
}

void touchExcept(const TouchPlan& plan)
{
  for (auto index = std::size_t{0}; index < plan.placed.size(); ++index) {
    if (std::ranges::find(plan.skip, index) == plan.skip.end()) {
      plan.atlas.touch(plan.placed[index].page, plan.placed[index].plot);
    }
  }
}
}

TEST_CASE("the presets are 2048 and 1024 pixel pages of 512 pixel plots")
{
  CHECK(DESKTOP_ATLAS_CONFIG.pageSize == 2048);
  CHECK(DESKTOP_ATLAS_CONFIG.maxPages == 4);
  CHECK(DESKTOP_ATLAS_CONFIG.plotSize == 512);
  CHECK(MOBILE_ATLAS_CONFIG.pageSize == 1024);
  CHECK(MOBILE_ATLAS_CONFIG.maxPages == 4);
  CHECK(MOBILE_ATLAS_CONFIG.plotSize == 512);
  CHECK(Atlas::create(DESKTOP_ATLAS_CONFIG).has_value());
  CHECK(Atlas::create(MOBILE_ATLAS_CONFIG).has_value());
}

TEST_CASE("the padding defaults to one pixel and the plot size to 512")
{
  const auto config = AtlasConfig{.pageSize = 2048, .maxPages = 1};
  CHECK(config.padding == 1);
  CHECK(config.plotSize == 512);
}

TEST_CASE("the edges of the configuration ranges are accepted")
{
  const auto config = GENERATE(AtlasConfig{.pageSize = 256,
                                           .maxPages = 1,
                                           .padding = 0,
                                           .plotSize = 64},
                               AtlasConfig{.pageSize = 4096,
                                           .maxPages = 16,
                                           .padding = 32,
                                           .plotSize = 1024},
                               AtlasConfig{.pageSize = 512,
                                           .maxPages = 16,
                                           .padding = 1,
                                           .plotSize = 128},
                               AtlasConfig{.pageSize = 256,
                                           .maxPages = 1,
                                           .padding = 0,
                                           .plotSize = 256});
  CHECK(Atlas::create(config).has_value());
}

TEST_CASE("a configuration outside the ranges is rejected")
{
  const auto config = GENERATE(AtlasConfig{.pageSize = 128,
                                           .maxPages = 1,
                                           .padding = 1,
                                           .plotSize = 64},
                               AtlasConfig{.pageSize = 8192,
                                           .maxPages = 1,
                                           .padding = 1,
                                           .plotSize = 512},
                               AtlasConfig{.pageSize = 3000,
                                           .maxPages = 1,
                                           .padding = 1,
                                           .plotSize = 512},
                               AtlasConfig{.pageSize = 2048,
                                           .maxPages = 0,
                                           .padding = 1,
                                           .plotSize = 512},
                               AtlasConfig{.pageSize = 2048,
                                           .maxPages = 17,
                                           .padding = 1,
                                           .plotSize = 512},
                               AtlasConfig{.pageSize = 2048,
                                           .maxPages = 4,
                                           .padding = 33,
                                           .plotSize = 512},
                               AtlasConfig{.pageSize = 2048,
                                           .maxPages = 4,
                                           .padding = 1,
                                           .plotSize = 32},
                               AtlasConfig{.pageSize = 2048,
                                           .maxPages = 4,
                                           .padding = 1,
                                           .plotSize = 48},
                               AtlasConfig{.pageSize = 256,
                                           .maxPages = 1,
                                           .padding = 1,
                                           .plotSize = 512},
                               AtlasConfig{.pageSize = 2048,
                                           .maxPages = 4,
                                           .padding = 1,
                                           .plotSize = 64});
  const auto atlas = Atlas::create(config);
  REQUIRE(!atlas.has_value());
  CHECK(nacar::is(atlas.error(), nacar::render_errors::ATLAS_CONFIG_INVALID));
}

TEST_CASE("an empty atlas holds no pages, plots or pixel bytes")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  CHECK(atlas.pageCount() == 0);
  CHECK(atlas.activePlotCount() == 0);
  CHECK(atlas.pixelBytes() == 0);
}

TEST_CASE("the first allocation activates one plot and its pixel storage")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto location = allocateOk(atlas, Size{.width = PLOT, .height = PLOT});
  CHECK(location.page == 0);
  CHECK(location.plot == 0);
  CHECK(location.x == 0);
  CHECK(location.y == 0);
  CHECK(atlas.pageCount() == 1);
  CHECK(atlas.activePlotCount() == 1);
  CHECK(atlas.pixelBytes() == static_cast<std::size_t>(PLOT) * PLOT);
}

TEST_CASE("a zero-size request gets no page and activates nothing")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto location = atlas.allocate(0, SMALL);
  REQUIRE(location.has_value());
  CHECK(location->page == NO_PAGE);
  CHECK(location->width == 0);
  CHECK(atlas.pageCount() == 0);
  CHECK(atlas.activePlotCount() == 0);
}

TEST_CASE("a request larger than one plot is too large even when a page could "
          "hold it")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto size = GENERATE(Size{.width = PLOT + 1, .height = 1},
                             Size{.width = 1, .height = PLOT + 1},
                             Size{.width = 600, .height = 600});
  const auto location = atlas.allocate(size.width, size.height);
  REQUIRE(!location.has_value());
  CHECK(nacar::is(location.error(), nacar::render_errors::ATLAS_TOO_LARGE));
  CHECK(atlas.activePlotCount() == 0);
}

TEST_CASE(
    "plots of a page are activated in index order with plot-local origins")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto first = allocateOk(atlas, Size{.width = PLOT, .height = PLOT});
  CHECK(first.plot == 0);
  const auto second = allocateOk(atlas, Size{.width = PLOT, .height = PLOT});
  const auto third = allocateOk(atlas, Size{.width = PLOT, .height = PLOT});
  const auto rest = fillPlots(atlas, 2);
  CHECK(second.plot == 1);
  CHECK(second.x == PLOT);
  CHECK(second.y == 0);
  CHECK(third.plot == 2);
  CHECK(third.x == 2 * PLOT);
  CHECK(rest[0].plot == 3);
  CHECK(rest[1].plot == 4);
  CHECK(rest[1].x == 0);
  CHECK(rest[1].y == PLOT);
}

TEST_CASE("a miss lands in the most recently used plot that has room")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  allocateOk(atlas, Size{.width = PLOT, .height = TALL});
  allocateOk(atlas, Size{.width = PLOT, .height = TALL});
  const auto miss = allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  CHECK(miss.plot == 1);
  CHECK(miss.x == PLOT);
  CHECK(miss.y == TALL + 1);
}

TEST_CASE("a full desktop atlas has 64 plots and refuses the next request")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto placed = fillPlots(atlas, DESKTOP_PLOTS);
  CHECK(placed.size() == DESKTOP_PLOTS);
  CHECK(atlas.pageCount() == 4);
  CHECK(atlas.activePlotCount() == DESKTOP_PLOTS);
  CHECK(atlas.pixelBytes() ==
        static_cast<std::size_t>(DESKTOP_PLOTS) * PLOT * PLOT);
  expectFull(atlas, Size{.width = SMALL, .height = SMALL});
}

TEST_CASE("a full mobile atlas has 16 plots and refuses the next request")
{
  auto atlas = makeAtlas(MOBILE_ATLAS_CONFIG);
  const auto placed = fillPlots(atlas, MOBILE_PLOTS);
  CHECK(placed.size() == MOBILE_PLOTS);
  CHECK(atlas.pixelBytes() ==
        static_cast<std::size_t>(MOBILE_PLOTS) * PLOT * PLOT);
  expectFull(atlas, Size{.width = PLOT, .height = PLOT});
}

TEST_CASE("the plot with the oldest stamp is evicted, not the lowest index")
{
  auto atlas = makeAtlas(MOBILE_ATLAS_CONFIG);
  const auto placed = fillPlots(atlas, MOBILE_PLOTS);
  atlas.beginFrame();
  touchExcept(TouchPlan{.atlas = atlas, .placed = placed, .skip = {12}});
  atlas.beginFrame();
  touchExcept(TouchPlan{.atlas = atlas, .placed = placed, .skip = {12, 3}});
  const auto victim = evictedPlot(atlas);
  CHECK(victim.page == placed[12].page);
  CHECK(victim.plot == placed[12].plot);
  CHECK(victim.generation == 1);
}

TEST_CASE("within a page the plot used longest ago is evicted, not the most "
          "recent one")
{
  auto atlas = makeAtlas(MOBILE_ATLAS_CONFIG);
  const auto placed = fillPlots(atlas, MOBILE_PLOTS);
  atlas.beginFrame();
  atlas.touch(placed[0].page, placed[0].plot);
  atlas.beginFrame();
  const auto victim = evictedPlot(atlas);
  CHECK(victim.page == placed[1].page);
  CHECK(victim.plot == placed[1].plot);
}

TEST_CASE("a plot used in the current frame is never evicted")
{
  auto atlas = makeAtlas(SINGLE_PLOT);
  allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  CHECK(!atlas.evictLeastRecentlyUsedPlot().has_value());
  atlas.beginFrame();
  CHECK(atlas.evictLeastRecentlyUsedPlot().has_value());
  CHECK(!atlas.evictLeastRecentlyUsedPlot().has_value());
}

TEST_CASE("the generation of a plot increases on every eviction")
{
  auto atlas = makeAtlas(SINGLE_PLOT);
  allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  CHECK(atlas.plotGeneration(0, 0) == 0);
  atlas.beginFrame();
  const auto first = evictedPlot(atlas);
  CHECK(first.generation == 1);
  CHECK(atlas.plotGeneration(0, 0) == 1);
  const auto refilled =
      allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  CHECK(refilled.page == 0);
  CHECK(refilled.plot == 0);
  CHECK(refilled.x == 0);
  atlas.beginFrame();
  const auto second = evictedPlot(atlas);
  CHECK(second.generation == 2);
}

TEST_CASE("an evicted plot keeps its pixel storage for reuse")
{
  auto atlas = makeAtlas(SINGLE_PLOT);
  allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  const auto bytes = atlas.pixelBytes();
  atlas.beginFrame();
  CHECK(atlas.evictLeastRecentlyUsedPlot().has_value());
  allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  CHECK(atlas.pixelBytes() == bytes);
  CHECK(atlas.activePlotCount() == 1);
}

TEST_CASE("evicting a dirty plot drops its pending upload")
{
  auto atlas = makeAtlas(SINGLE_PLOT);
  const auto location =
      allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  writeOk(
      WriteOkSpec{.atlas = atlas, .location = location, .value = MARK_FIRST});
  atlas.beginFrame();
  REQUIRE(atlas.evictLeastRecentlyUsedPlot().has_value());
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("a write outside its plot, short pixels or a bad index is rejected")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto location =
      allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  auto outside = location;
  outside.x = PLOT - 2;
  const auto pixels =
      std::vector<std::uint8_t>(static_cast<std::size_t>(SMALL) * SMALL,
                                MARK_FIRST);
  const auto crossing =
      atlas.write(outside, AtlasBitmap{.pitch = SMALL, .pixels = pixels});
  REQUIRE(!crossing.has_value());
  CHECK(nacar::is(crossing.error(), nacar::render_errors::ATLAS_INVALID_WRITE));
  const auto shortPixels =
      atlas.write(location,
                  AtlasBitmap{.pitch = SMALL,
                              .pixels = std::span<const std::uint8_t>{}});
  REQUIRE(!shortPixels.has_value());
  CHECK(nacar::is(shortPixels.error(),
                  nacar::render_errors::ATLAS_INVALID_WRITE));
  auto badPage = location;
  badPage.page = 9;
  const auto page =
      atlas.write(badPage, AtlasBitmap{.pitch = SMALL, .pixels = pixels});
  REQUIRE(!page.has_value());
  CHECK(nacar::is(page.error(), nacar::render_errors::ATLAS_INVALID_PAGE));
  auto badPlot = location;
  badPlot.plot = 99;
  const auto plot =
      atlas.write(badPlot, AtlasBitmap{.pitch = SMALL, .pixels = pixels});
  REQUIRE(!plot.has_value());
  CHECK(nacar::is(plot.error(), nacar::render_errors::ATLAS_INVALID_PAGE));
}

TEST_CASE("uploads carry one entry per dirty plot with its origin, dirty rect "
          "and stride")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  const auto first = allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  const auto second = allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  writeOk(WriteOkSpec{.atlas = atlas, .location = first, .value = MARK_FIRST});
  writeOk(
      WriteOkSpec{.atlas = atlas, .location = second, .value = MARK_SECOND});
  const auto big = allocateOk(atlas, Size{.width = PLOT, .height = PLOT});
  writeOk(WriteOkSpec{.atlas = atlas, .location = big, .value = MARK_BIG});
  const auto uploads = atlas.takeUploads();
  REQUIRE(uploads.size() == 2);
  CHECK(uploads[0].page == 0);
  CHECK(uploads[0].originX == 0);
  CHECK(uploads[0].originY == 0);
  CHECK(uploads[0].dirty.x == 0);
  CHECK(uploads[0].dirty.y == 0);
  CHECK(uploads[0].dirty.width == 2 * SMALL + 1);
  CHECK(uploads[0].dirty.height == SMALL);
  CHECK(uploads[0].pitch == PLOT);
  CHECK(uploads[0].pixels.size() == static_cast<std::size_t>(PLOT) * PLOT);
  CHECK(uploads[0].pixels[0] == MARK_FIRST);
  CHECK(uploads[0].pixels[second.x - uploads[0].originX] == MARK_SECOND);
  CHECK(uploads[1].originX == PLOT);
  CHECK(uploads[1].dirty.width == PLOT);
  CHECK(uploads[1].dirty.height == PLOT);
  CHECK(uploads[1].pixels[0] == MARK_BIG);
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("the dirty rect of a frame covers every write whatever the write "
          "order")
{
  for (const auto& order : WRITE_ORDERS) {
    auto atlas = makeAtlas(SINGLE_PLOT);
    const auto first = allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
    const auto second =
        allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
    const auto tall = allocateOk(atlas, Size{.width = SMALL, .height = TALL});
    const auto placed = std::array<AtlasLocation, 3>{first, second, tall};
    REQUIRE(placed[1].y == placed[0].y);
    REQUIRE(placed[1].x > placed[0].x);
    REQUIRE(placed[2].y > placed[0].y);
    for (const auto index : order) {
      writeOk(WriteOkSpec{.atlas = atlas,
                          .location = placed.at(index),
                          .value = MARK_FIRST});
    }
    const auto uploads = atlas.takeUploads();
    REQUIRE(uploads.size() == 1);
    for (const auto& location : placed) {
      CHECK(covers(uploads[0], location));
    }
  }
}

TEST_CASE("takeUploads is empty when no plot was written")
{
  auto atlas = makeAtlas(DESKTOP_ATLAS_CONFIG);
  allocateOk(atlas, Size{.width = SMALL, .height = SMALL});
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("the pixels of a plot hold the bytes written at each location",
          "[render][atlas]")
{
  auto created = Atlas::create(SINGLE_PLOT);
  REQUIRE(created.has_value());
  auto atlas = std::move(created).value();
  const auto placed = atlas.allocate(3, 2);
  REQUIRE(placed.has_value());
  const auto bytes = std::array<std::uint8_t, 6>{1, 2, 3, 4, 5, 6};
  REQUIRE(atlas.write(*placed, AtlasBitmap{.pitch = 3, .pixels = bytes})
              .has_value());

  const auto pixels = atlas.plotPixels(placed->page, placed->plot);
  REQUIRE(pixels.size() == static_cast<std::size_t>(PLOT) * PLOT);
  for (auto row = std::uint32_t{0}; row < 2; ++row) {
    for (auto column = std::uint32_t{0}; column < 3; ++column) {
      const auto offset =
          static_cast<std::size_t>(placed->y + row) * PLOT + placed->x + column;
      CHECK(pixels[offset] == bytes.at(row * 3U + column));
    }
  }
  CHECK(atlas.plotPixels(placed->page + 1U, 0).empty());
  CHECK(atlas.plotPixels(0, 1).empty());
}

TEST_CASE("the pixels at a location in a later plot are read from that plot",
          "[render][atlas]")
{
  auto created = Atlas::create(AtlasConfig{.pageSize = 512,
                                           .maxPages = 1,
                                           .padding = 1,
                                           .plotSize = 256});
  REQUIRE(created.has_value());
  auto atlas = std::move(created).value();
  const auto whole = atlas.allocate(256, 256);
  REQUIRE(whole.has_value());
  const auto placed = atlas.allocate(3, 2);
  REQUIRE(placed.has_value());
  REQUIRE(placed->plot != whole->plot);
  const auto bytes = std::array<std::uint8_t, 6>{7, 8, 9, 10, 11, 12};
  REQUIRE(atlas.write(*placed, AtlasBitmap{.pitch = 3, .pixels = bytes})
              .has_value());

  const auto pixels = atlas.pixelsAt(*placed);
  REQUIRE(pixels.size() >= 256U * 2U + 3U);
  for (auto row = std::size_t{0}; row < 2; ++row) {
    for (auto column = std::size_t{0}; column < 3; ++column) {
      CHECK(pixels[row * 256U + column] == bytes.at(row * 3U + column));
    }
  }
  CHECK(atlas
            .pixelsAt(AtlasLocation{.page = 0,
                                    .plot = 0,
                                    .x = 9999,
                                    .y = 0,
                                    .width = 1,
                                    .height = 1})
            .empty());
}
