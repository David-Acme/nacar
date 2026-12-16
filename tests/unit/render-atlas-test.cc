#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <utility>
#include <vector>

using nacar::render::Atlas;
using nacar::render::AtlasBitmap;
using nacar::render::AtlasConfig;
using nacar::render::AtlasLocation;
using nacar::render::DESKTOP_ATLAS_CONFIG;
using nacar::render::MOBILE_ATLAS_CONFIG;
using nacar::render::NO_PAGE;

namespace
{
struct Size
{
  std::uint32_t width;
  std::uint32_t height;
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
}

TEST_CASE("the desktop and mobile presets are valid atlas configurations")
{
  CHECK(DESKTOP_ATLAS_CONFIG.pageSize == 2048);
  CHECK(DESKTOP_ATLAS_CONFIG.maxPages == 4);
  CHECK(MOBILE_ATLAS_CONFIG.pageSize == 1024);
  CHECK(MOBILE_ATLAS_CONFIG.maxPages == 4);
  CHECK(Atlas::create(DESKTOP_ATLAS_CONFIG).has_value());
  CHECK(Atlas::create(MOBILE_ATLAS_CONFIG).has_value());
}

TEST_CASE("the padding defaults to one pixel")
{
  const auto config = AtlasConfig{.pageSize = 256, .maxPages = 1};
  CHECK(config.padding == 1);
}

TEST_CASE("the edges of the configuration ranges are accepted")
{
  const auto config =
      GENERATE(AtlasConfig{.pageSize = 256, .maxPages = 1, .padding = 0},
               AtlasConfig{.pageSize = 4096, .maxPages = 16, .padding = 32},
               AtlasConfig{.pageSize = 512, .maxPages = 16, .padding = 1});
  CHECK(Atlas::create(config).has_value());
}

TEST_CASE("a configuration outside the ranges is rejected")
{
  const auto config =
      GENERATE(AtlasConfig{.pageSize = 0, .maxPages = 4, .padding = 1},
               AtlasConfig{.pageSize = 128, .maxPages = 4, .padding = 1},
               AtlasConfig{.pageSize = 255, .maxPages = 4, .padding = 1},
               AtlasConfig{.pageSize = 300, .maxPages = 4, .padding = 1},
               AtlasConfig{.pageSize = 4097, .maxPages = 4, .padding = 1},
               AtlasConfig{.pageSize = 8192, .maxPages = 4, .padding = 1},
               AtlasConfig{.pageSize = 1024, .maxPages = 0, .padding = 1},
               AtlasConfig{.pageSize = 1024, .maxPages = 17, .padding = 1},
               AtlasConfig{.pageSize = 1024, .maxPages = 4, .padding = 33});
  const auto atlas = Atlas::create(config);
  REQUIRE_FALSE(atlas.has_value());
  CHECK(nacar::is(atlas.error(), nacar::render_errors::ATLAS_CONFIG_INVALID));
}

TEST_CASE("a zero-size request takes no space and creates no page")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 2});
  const auto empty = atlas.allocate(0, 0);
  REQUIRE(empty.has_value());
  CHECK(empty.value().page == NO_PAGE);
  CHECK(empty.value().width == 0);
  CHECK(empty.value().height == 0);
  CHECK(atlas.allocate(0, 200).value().width == 0);
  CHECK(atlas.allocate(200, 0).value().height == 0);
  CHECK(atlas.pageCount() == 0);
  CHECK(atlas.takeUploads().empty());
  const auto first = allocateOk(atlas, {.width = 1, .height = 1});
  CHECK(first.page == 0);
  CHECK(first.x == 0);
  CHECK(first.y == 0);
}

TEST_CASE("a rectangle exactly as large as a page fills it")
{
  auto atlas = makeAtlas({.pageSize = 2048, .maxPages = 1});
  const auto whole = allocateOk(atlas, {.width = 2048, .height = 2048});
  CHECK(whole.page == 0);
  CHECK(whole.x == 0);
  CHECK(whole.y == 0);
  CHECK(whole.width == 2048);
  CHECK(whole.height == 2048);
  const auto next = atlas.allocate(1, 1);
  REQUIRE_FALSE(next.has_value());
  CHECK(nacar::is(next.error(), nacar::render_errors::ATLAS_FULL));
}

TEST_CASE("a rectangle one pixel larger than a page is too large")
{
  auto atlas = makeAtlas({.pageSize = 2048, .maxPages = 4});
  const auto dimensions =
      GENERATE(std::pair<std::uint32_t, std::uint32_t>{2049, 1},
               std::pair<std::uint32_t, std::uint32_t>{1, 2049},
               std::pair<std::uint32_t, std::uint32_t>{2049, 2049});
  const auto location = atlas.allocate(dimensions.first, dimensions.second);
  REQUIRE_FALSE(location.has_value());
  CHECK(nacar::is(location.error(), nacar::render_errors::ATLAS_TOO_LARGE));
  CHECK(atlas.pageCount() == 0);
}

TEST_CASE("a page is created only when the pages in use have no room")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 2});
  CHECK(atlas.pageCount() == 0);
  const auto first = allocateOk(atlas, {.width = 256, .height = 256});
  CHECK(first.page == 0);
  CHECK(atlas.pageCount() == 1);
  const auto second = allocateOk(atlas, {.width = 1, .height = 1});
  CHECK(second.page == 1);
  CHECK(second.x == 0);
  CHECK(second.y == 0);
  CHECK(atlas.pageCount() == 2);
}

TEST_CASE("the atlas reports full when every page is full")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 2});
  REQUIRE(atlas.allocate(256, 256).has_value());
  REQUIRE(atlas.allocate(256, 256).has_value());
  const auto location = atlas.allocate(1, 1);
  REQUIRE_FALSE(location.has_value());
  CHECK(nacar::is(location.error(), nacar::render_errors::ATLAS_FULL));
  CHECK(atlas.pageCount() == 2);
}

TEST_CASE("a cleared page is free again from its origin")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  REQUIRE(atlas.allocate(256, 256).has_value());
  REQUIRE_FALSE(atlas.allocate(1, 1).has_value());
  REQUIRE(atlas.clearPage(0).has_value());
  const auto reused = allocateOk(atlas, {.width = 256, .height = 256});
  CHECK(reused.page == 0);
  CHECK(reused.x == 0);
  CHECK(reused.y == 0);
}

TEST_CASE("clearing a page that is not in use is rejected")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 2});
  const auto page = GENERATE(std::uint32_t{0}, std::uint32_t{1}, NO_PAGE);
  const auto cleared = atlas.clearPage(page);
  REQUIRE_FALSE(cleared.has_value());
  CHECK(nacar::is(cleared.error(), nacar::render_errors::ATLAS_INVALID_PAGE));
  REQUIRE(atlas.allocate(1, 1).has_value());
  CHECK_FALSE(atlas.clearPage(1).has_value());
  CHECK(atlas.clearPage(0).has_value());
}

TEST_CASE("write copies the rows of the bitmap into the page")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto location = allocateOk(atlas, {.width = 3, .height = 2});
  const auto pixels = std::vector<std::uint8_t>{1, 2, 3, 9, 9, 4, 5, 6, 9, 9};
  REQUIRE(atlas.write(location, AtlasBitmap{.pitch = 5, .pixels = pixels})
              .has_value());
  const auto uploads = atlas.takeUploads();
  REQUIRE(uploads.size() == 1);
  CHECK(uploads[0].pitch == 256);
  CHECK(uploads[0].pixels.size() == 256U * 256U);
  CHECK(uploads[0].pixels[0] == 1);
  CHECK(uploads[0].pixels[2] == 3);
  CHECK(uploads[0].pixels[3] == 0);
  CHECK(uploads[0].pixels[256] == 4);
  CHECK(uploads[0].pixels[258] == 6);
  CHECK(uploads[0].pixels[259] == 0);
}

TEST_CASE("a bitmap of exactly the required length is accepted")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto location = allocateOk(atlas, {.width = 4, .height = 3});
  const auto pixels = std::vector<std::uint8_t>(2 * 7 + 4, 7);
  CHECK(atlas.write(location, AtlasBitmap{.pitch = 7, .pixels = pixels})
            .has_value());
}

TEST_CASE("a zero-size write is accepted and changes nothing")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto empty = atlas.allocate(0, 0);
  REQUIRE(empty.has_value());
  CHECK(atlas.write(empty.value(), AtlasBitmap{.pitch = 0, .pixels = {}})
            .has_value());
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("a write that leaves its page or lacks pixels is rejected")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  REQUIRE(atlas.allocate(1, 1).has_value());
  const auto pixels = std::vector<std::uint8_t>(64, 1);
  const auto rejected = [&atlas](const AtlasLocation& location,
                                 const AtlasBitmap& bitmap) {
    const auto written = atlas.write(location, bitmap);
    return !written.has_value() &&
           nacar::is(written.error(),
                     nacar::render_errors::ATLAS_INVALID_WRITE);
  };
  CHECK(rejected(AtlasLocation{.page = 0,
                               .x = 250,
                               .y = 0,
                               .width = 10,
                               .height = 1},
                 AtlasBitmap{.pitch = 10, .pixels = pixels}));
  CHECK(rejected(AtlasLocation{.page = 0,
                               .x = 0,
                               .y = 250,
                               .width = 1,
                               .height = 10},
                 AtlasBitmap{.pitch = 1, .pixels = pixels}));
  CHECK(rejected(AtlasLocation{.page = 1,
                               .x = 0,
                               .y = 0,
                               .width = 1,
                               .height = 1},
                 AtlasBitmap{.pitch = 1, .pixels = pixels}));
  CHECK(rejected(AtlasLocation{.page = NO_PAGE,
                               .x = 0,
                               .y = 0,
                               .width = 1,
                               .height = 1},
                 AtlasBitmap{.pitch = 1, .pixels = pixels}));
  CHECK(rejected(AtlasLocation{.page = 0,
                               .x = 0,
                               .y = 0,
                               .width = 4,
                               .height = 4},
                 AtlasBitmap{.pitch = 3, .pixels = pixels}));
  CHECK(rejected(
      AtlasLocation{.page = 0, .x = 0, .y = 0, .width = 4, .height = 4},
      AtlasBitmap{.pitch = 4,
                  .pixels = std::span<const std::uint8_t>{pixels}.first(15)}));
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("the dirty rectangle of a page is the union of its writes")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  REQUIRE(atlas.allocate(1, 1).has_value());
  const auto pixels = std::vector<std::uint8_t>(64, 5);
  REQUIRE(atlas
              .write(AtlasLocation{.page = 0,
                                   .x = 0,
                                   .y = 0,
                                   .width = 2,
                                   .height = 2},
                     AtlasBitmap{.pitch = 2, .pixels = pixels})
              .has_value());
  REQUIRE(atlas
              .write(AtlasLocation{.page = 0,
                                   .x = 10,
                                   .y = 5,
                                   .width = 3,
                                   .height = 1},
                     AtlasBitmap{.pitch = 3, .pixels = pixels})
              .has_value());
  const auto uploads = atlas.takeUploads();
  REQUIRE(uploads.size() == 1);
  CHECK(uploads[0].dirty.x == 0);
  CHECK(uploads[0].dirty.y == 0);
  CHECK(uploads[0].dirty.width == 13);
  CHECK(uploads[0].dirty.height == 6);
}

TEST_CASE("takeUploads resets the dirty state of every page")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto location = allocateOk(atlas, {.width = 4, .height = 4});
  REQUIRE(atlas
              .write(location,
                     AtlasBitmap{.pitch = 4,
                                 .pixels = std::vector<std::uint8_t>(16, 1)})
              .has_value());
  CHECK(atlas.takeUploads().size() == 1);
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("a page that was allocated but not written reports no upload")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 2});
  REQUIRE(atlas.allocate(256, 256).has_value());
  REQUIRE(atlas.allocate(4, 4).has_value());
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE(
    "a page reports one upload per frame however many glyphs were written")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto pixels = std::vector<std::uint8_t>(16, 2);
  for (auto index = 0U; index < 100U; ++index) {
    const auto location = allocateOk(atlas, {.width = 4, .height = 4});
    REQUIRE(atlas.write(location, AtlasBitmap{.pitch = 4, .pixels = pixels})
                .has_value());
  }
  const auto uploads = atlas.takeUploads();
  REQUIRE(uploads.size() == 1);
  CHECK(uploads[0].page == 0);
}

TEST_CASE("every page with writes reports its own upload in page order")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 3});
  const auto pixels = std::vector<std::uint8_t>(4, 3);
  for (const auto page :
       {std::uint32_t{0}, std::uint32_t{1}, std::uint32_t{2}}) {
    REQUIRE(atlas.allocate(256, 256).has_value());
    REQUIRE(atlas
                .write(AtlasLocation{.page = page,
                                     .x = 0,
                                     .y = 0,
                                     .width = 2,
                                     .height = 2},
                       AtlasBitmap{.pitch = 2, .pixels = pixels})
                .has_value());
  }
  const auto uploads = atlas.takeUploads();
  REQUIRE(uploads.size() == 3);
  CHECK(uploads[0].page == 0);
  CHECK(uploads[1].page == 1);
  CHECK(uploads[2].page == 2);
}

TEST_CASE("clearing a page drops its pending upload")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto location = allocateOk(atlas, {.width = 4, .height = 4});
  REQUIRE(atlas
              .write(location,
                     AtlasBitmap{.pitch = 4,
                                 .pixels = std::vector<std::uint8_t>(16, 1)})
              .has_value());
  REQUIRE(atlas.clearPage(0).has_value());
  CHECK(atlas.takeUploads().empty());
}

TEST_CASE("a cleared page reports only the writes made after the clear")
{
  auto atlas = makeAtlas({.pageSize = 256, .maxPages = 1});
  const auto first = allocateOk(atlas, {.width = 4, .height = 4});
  REQUIRE(
      atlas
          .write(first, AtlasBitmap{.pitch = 4,
                                    .pixels = std::vector<std::uint8_t>(16, 1)})
          .has_value());
  REQUIRE(atlas.clearPage(0).has_value());
  const auto second = allocateOk(atlas, {.width = 1, .height = 1});
  REQUIRE(
      atlas
          .write(second, AtlasBitmap{.pitch = 1,
                                     .pixels = std::vector<std::uint8_t>(1, 2)})
          .has_value());
  const auto uploads = atlas.takeUploads();
  REQUIRE(uploads.size() == 1);
  CHECK(uploads[0].dirty.x == 0);
  CHECK(uploads[0].dirty.y == 0);
  CHECK(uploads[0].dirty.width == 1);
  CHECK(uploads[0].dirty.height == 1);
}
