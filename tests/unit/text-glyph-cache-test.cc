#include "render/atlas/atlas.hxx"
#include "text-test-font.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/glyph-cache-errors.hxx"
#include "text/glyph-cache.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <utility>
#include <vector>

using nacar::render::AtlasConfig;
using nacar::render::DESKTOP_ATLAS_CONFIG;
using nacar::render::MOBILE_ATLAS_CONFIG;
using nacar::render::NO_PAGE;
using nacar::text::CachedGlyph;
using nacar::text::FontFace;
using nacar::text::GlyphCache;
using nacar::text::GlyphKey;

namespace
{
constexpr std::uint32_t GLYPH_SPACE = 1;
constexpr std::uint32_t GLYPH_A = 34;
constexpr std::uint32_t GLYPH_V = 55;
constexpr std::uint32_t SIZE_12_PX = 12 * 64;
constexpr std::uint32_t SIZE_16_PX = 16 * 64;
constexpr std::uint32_t SIZE_600_PX = 600 * 64;
constexpr std::uint32_t FACE_KEY = 7;
constexpr std::uint32_t SUBPIXELS = 4;
constexpr std::uint32_t FIRST_LETTER = 34;
constexpr std::uint32_t LETTER_COUNT = 40;
constexpr std::uint32_t CROWD_COUNT = 1600;
constexpr std::uint32_t CROWD_FILL = 1536;
constexpr std::uint32_t DENSE_LIMIT = 2400;
constexpr std::uint32_t SURVIVORS = 400;
constexpr std::uint32_t TWO_PLOT_SLOTS = 4096;
constexpr std::uint32_t ONE_PLOT_PAGE = 512;
constexpr std::uint32_t FOUR_PLOT_PAGE = 1024;
constexpr std::uint32_t CHURN_SET = 9;
constexpr std::uint32_t CHURN_FIRST_SIZE = 620 * 64;
constexpr std::uint32_t CHURN_SECOND_SIZE = 640 * 64;
constexpr auto CHURN_LETTERS = std::to_array<std::uint32_t>(
    {34, 35, 36, 37, 38, 39, 40, 41, 44, 45, 46, 47, 48, 49});
constexpr std::uint32_t CHURN_CYCLES = 6;
constexpr std::uint32_t MOBILE_PLOTS = 16;
constexpr auto ONE_PLOT = AtlasConfig{.pageSize = ONE_PLOT_PAGE,
                                      .maxPages = 1,
                                      .padding = 1,
                                      .plotSize = 512};
constexpr auto FOUR_PLOTS = AtlasConfig{.pageSize = FOUR_PLOT_PAGE,
                                        .maxPages = 1,
                                        .padding = 1,
                                        .plotSize = 512};
constexpr auto TWO_PLOTS = AtlasConfig{.pageSize = ONE_PLOT_PAGE,
                                       .maxPages = 2,
                                       .padding = 1,
                                       .plotSize = 512};

FontFace loadTestFace()
{
  auto face = FontFace::load(nacar::test::textTestFontBytes(),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}

GlyphCache makeCache(const AtlasConfig& config)
{
  auto cache = GlyphCache::create(config);
  REQUIRE(cache.has_value());
  return std::move(cache).value();
}

struct KeyOfSpec
{
  std::uint32_t glyphId = 0;
  std::uint32_t sizeRaw = 0;
  std::uint32_t subpixel = 0;
  std::uint32_t faceKey = FACE_KEY;
};

GlyphKey keyOf(KeyOfSpec spec)
{
  const auto [glyphId, sizeRaw, subpixel, faceKey] = spec;
  return GlyphKey{.faceKey = faceKey,
                  .glyphId = glyphId,
                  .sizeRaw = sizeRaw,
                  .subpixel = subpixel};
}

GlyphKey crowdKey(std::uint32_t index)
{
  const auto letter = FIRST_LETTER + index % LETTER_COUNT;
  const auto subpixel = (index / LETTER_COUNT) % SUBPIXELS;
  const auto size = SIZE_12_PX + (index / (LETTER_COUNT * SUBPIXELS)) * 64;
  return keyOf(KeyOfSpec{.glyphId = letter,
                         .sizeRaw = size,
                         .subpixel = subpixel,
                         .faceKey = FACE_KEY});
}

GlyphKey churnKey(std::uint32_t index)
{
  const auto letter = CHURN_LETTERS.at(index % CHURN_LETTERS.size());
  const auto sizeRaw =
      index < CHURN_LETTERS.size() ? CHURN_FIRST_SIZE : CHURN_SECOND_SIZE;
  return keyOf(KeyOfSpec{.glyphId = letter,
                         .sizeRaw = sizeRaw,
                         .subpixel = 0,
                         .faceKey = FACE_KEY});
}

struct RasterizedSpec
{
  GlyphCache& cache;
  FontFace& face;
  const GlyphKey& key;
};

CachedGlyph rasterized(RasterizedSpec spec)
{
  const auto [cache, face, key] = spec;
  auto glyph = cache.lookupOrRasterize(face, key);
  REQUIRE(glyph.has_value());
  return glyph.value();
}

CachedGlyph hitAt(const std::optional<CachedGlyph>& hit)
{
  REQUIRE(hit.has_value());
  return hit.value_or(CachedGlyph{});
}
}

TEST_CASE("a glyph is rasterized once and then served from the table")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  const auto key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                   .sizeRaw = SIZE_16_PX,
                                   .subpixel = 0,
                                   .faceKey = FACE_KEY});
  CHECK(!cache.lookup(key).has_value());
  const auto first =
      rasterized(RasterizedSpec{.cache = cache, .face = face, .key = key});
  const auto second = hitAt(cache.lookup(key));
  CHECK(second.location.page == first.location.page);
  CHECK(second.location.plot == first.location.plot);
  CHECK(second.location.x == first.location.x);
  CHECK(second.location.y == first.location.y);
  CHECK(cache.rasterizations() == 1);
  CHECK(cache.entryCount() == 1);
}

TEST_CASE("the first glyph that has ink activates one plot")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  CHECK(cache.atlas().activePlotCount() == 0);
  const auto glyph =
      rasterized(RasterizedSpec{.cache = cache,
                                .face = face,
                                .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                       .sizeRaw = SIZE_16_PX,
                                                       .subpixel = 0,
                                                       .faceKey = FACE_KEY})});
  CHECK(glyph.location.page == 0);
  CHECK(glyph.location.plot == 0);
  CHECK(cache.atlas().activePlotCount() == 1);
}

TEST_CASE("a space is cached without a plot")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  const auto key = keyOf(KeyOfSpec{.glyphId = GLYPH_SPACE,
                                   .sizeRaw = SIZE_16_PX,
                                   .subpixel = 0,
                                   .faceKey = FACE_KEY});
  const auto space =
      rasterized(RasterizedSpec{.cache = cache, .face = face, .key = key});
  CHECK(space.location.page == NO_PAGE);
  CHECK(cache.atlas().activePlotCount() == 0);
  CHECK(hitAt(cache.lookup(key)).location.page == NO_PAGE);
  CHECK(cache.rasterizations() == 1);
}

TEST_CASE("the four subpixel offsets of a glyph are cached apart")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  for (auto subpixel = std::uint32_t{0}; subpixel < SUBPIXELS; ++subpixel) {
    rasterized(RasterizedSpec{.cache = cache,
                              .face = face,
                              .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                     .sizeRaw = SIZE_16_PX,
                                                     .subpixel = subpixel,
                                                     .faceKey = FACE_KEY})});
  }
  CHECK(cache.entryCount() == SUBPIXELS);
  CHECK(cache.rasterizations() == SUBPIXELS);
}

TEST_CASE("the table grows past its load limit and keeps every entry reachable")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  auto stored = std::vector<CachedGlyph>{};
  for (auto index = std::uint32_t{0}; index < CROWD_COUNT; ++index) {
    stored.push_back(rasterized(
        RasterizedSpec{.cache = cache, .face = face, .key = crowdKey(index)}));
  }
  CHECK(cache.entryCount() == CROWD_COUNT);
  CHECK(cache.slotCount() >= 4096);
  for (auto index = std::uint32_t{0}; index < CROWD_COUNT; ++index) {
    const auto hit = hitAt(cache.lookup(crowdKey(index)));
    CHECK(hit.location.page == stored[index].location.page);
    CHECK(hit.location.x == stored[index].location.x);
    CHECK(hit.location.y == stored[index].location.y);
  }
}

TEST_CASE("zero-size glyphs never fail the table, which grows on demand")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  for (auto index = std::uint32_t{0}; index < CROWD_COUNT; ++index) {
    const auto key = keyOf(KeyOfSpec{.glyphId = GLYPH_SPACE,
                                     .sizeRaw = 64 + index,
                                     .subpixel = index % SUBPIXELS,
                                     .faceKey = FACE_KEY});
    const auto space =
        rasterized(RasterizedSpec{.cache = cache, .face = face, .key = key});
    CHECK(space.location.page == NO_PAGE);
  }
  CHECK(cache.entryCount() == CROWD_COUNT);
  CHECK(cache.atlas().activePlotCount() == 0);
  CHECK(cache.slotCount() >= 4096);
}

TEST_CASE(
    "a crowded table evicts its stale plot before it exceeds the load limit")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  for (auto index = std::uint32_t{0}; index < CROWD_FILL; ++index) {
    rasterized(
        RasterizedSpec{.cache = cache, .face = face, .key = crowdKey(index)});
  }
  REQUIRE(cache.entryCount() == CROWD_FILL);
  REQUIRE(cache.atlas().activePlotCount() == 1);
  cache.beginFrame();
  rasterized(RasterizedSpec{.cache = cache,
                            .face = face,
                            .key = crowdKey(CROWD_FILL)});
  CHECK(cache.plotEvictions() == 1);
  CHECK(cache.entryCount() == 1);
  CHECK(!cache.lookup(crowdKey(0)).has_value());
  CHECK(cache.entryCount() * 4 < cache.slotCount() * 3);
}

TEST_CASE("evicting a plot keeps the other plot reachable across the erased "
          "cluster")
{
  auto cache = makeCache(TWO_PLOTS);
  auto face = loadTestFace();
  auto evicted = std::vector<std::uint32_t>{};
  auto kept = std::vector<std::uint32_t>{};
  auto keptGlyphs = std::vector<CachedGlyph>{};
  for (auto index = std::uint32_t{0};
       index < DENSE_LIMIT && kept.size() < SURVIVORS; ++index) {
    const auto glyph = rasterized(
        RasterizedSpec{.cache = cache, .face = face, .key = crowdKey(index)});
    if (glyph.location.page == 0) {
      evicted.push_back(index);
    }
    else {
      kept.push_back(index);
      keptGlyphs.push_back(glyph);
    }
  }
  REQUIRE(kept.size() == SURVIVORS);
  REQUIRE(cache.atlas().activePlotCount() == 2);
  REQUIRE(cache.slotCount() == TWO_PLOT_SLOTS);
  cache.beginFrame();
  for (auto position = std::size_t{0}; position < kept.size(); ++position) {
    CHECK(cache.lookup(crowdKey(kept[position])).has_value());
  }
  const auto rasterizedBefore = cache.rasterizations();
  const auto fresh =
      rasterized(RasterizedSpec{.cache = cache,
                                .face = face,
                                .key = keyOf(KeyOfSpec{.glyphId = FIRST_LETTER,
                                                       .sizeRaw = SIZE_600_PX,
                                                       .subpixel = 0,
                                                       .faceKey = FACE_KEY})});
  CHECK(fresh.location.page == 0);
  CHECK(cache.plotEvictions() == 1);
  CHECK(cache.entryCount() == kept.size() + 1);
  for (const auto index : evicted) {
    CHECK(!cache.lookup(crowdKey(index)).has_value());
  }
  for (auto position = std::size_t{0}; position < kept.size(); ++position) {
    const auto glyph =
        rasterized(RasterizedSpec{.cache = cache,
                                  .face = face,
                                  .key = crowdKey(kept[position])});
    CHECK(glyph.location.page == keptGlyphs[position].location.page);
    CHECK(glyph.location.x == keptGlyphs[position].location.x);
    CHECK(glyph.location.y == keptGlyphs[position].location.y);
  }
  CHECK(cache.rasterizations() == rasterizedBefore + 1);
  CHECK(cache.entryCount() == kept.size() + 1);
}

TEST_CASE("a glyph that does not fit evicts the plot when that plot is stale")
{
  auto cache = makeCache(ONE_PLOT);
  auto face = loadTestFace();
  const auto first =
      rasterized(RasterizedSpec{.cache = cache,
                                .face = face,
                                .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                       .sizeRaw = SIZE_600_PX,
                                                       .subpixel = 0,
                                                       .faceKey = FACE_KEY})});
  CHECK(first.location.plot == 0);
  cache.beginFrame();
  const auto second =
      rasterized(RasterizedSpec{.cache = cache,
                                .face = face,
                                .key = keyOf(KeyOfSpec{.glyphId = GLYPH_V,
                                                       .sizeRaw = SIZE_600_PX,
                                                       .subpixel = 0,
                                                       .faceKey = FACE_KEY})});
  CHECK(second.location.plot == 0);
  CHECK(cache.plotEvictions() == 1);
  CHECK(!cache
             .lookup(keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                     .sizeRaw = SIZE_600_PX,
                                     .subpixel = 0,
                                     .faceKey = FACE_KEY}))
             .has_value());
  CHECK(cache.entryCount() == 1);
}

TEST_CASE("a glyph used in the current frame is not evicted, the request "
          "reports glyph-cache-full")
{
  auto cache = makeCache(ONE_PLOT);
  auto face = loadTestFace();
  rasterized(RasterizedSpec{.cache = cache,
                            .face = face,
                            .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                   .sizeRaw = SIZE_600_PX,
                                                   .subpixel = 0,
                                                   .faceKey = FACE_KEY})});
  const auto full =
      cache.lookupOrRasterize(face, keyOf(KeyOfSpec{.glyphId = GLYPH_V,
                                                    .sizeRaw = SIZE_600_PX,
                                                    .subpixel = 0,
                                                    .faceKey = FACE_KEY}));
  REQUIRE(!full.has_value());
  CHECK(nacar::is(full.error(), nacar::text_errors::GLYPH_CACHE_FULL));
  CHECK(cache.plotEvictions() == 0);
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
}

TEST_CASE("a hit in the current frame protects its plot from eviction")
{
  auto cache = makeCache(ONE_PLOT);
  auto face = loadTestFace();
  rasterized(RasterizedSpec{.cache = cache,
                            .face = face,
                            .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                   .sizeRaw = SIZE_600_PX,
                                                   .subpixel = 0,
                                                   .faceKey = FACE_KEY})});
  cache.beginFrame();
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
  const auto full =
      cache.lookupOrRasterize(face, keyOf(KeyOfSpec{.glyphId = GLYPH_V,
                                                    .sizeRaw = SIZE_600_PX,
                                                    .subpixel = 0,
                                                    .faceKey = FACE_KEY}));
  REQUIRE(!full.has_value());
  CHECK(nacar::is(full.error(), nacar::text_errors::GLYPH_CACHE_FULL));
  CHECK(cache.plotEvictions() == 0);
}

TEST_CASE(
    "the least recently used plot is evicted, the plot hit in this frame stays")
{
  auto cache = makeCache(FOUR_PLOTS);
  auto face = loadTestFace();
  for (auto letter = std::uint32_t{0}; letter < 4; ++letter) {
    const auto glyph = rasterized(
        RasterizedSpec{.cache = cache,
                       .face = face,
                       .key = keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + letter,
                                              .sizeRaw = SIZE_600_PX,
                                              .subpixel = 0,
                                              .faceKey = FACE_KEY})});
    CHECK(glyph.location.plot == letter);
  }
  REQUIRE(cache.atlas().activePlotCount() == 4);
  cache.beginFrame();
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + 1,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + 2,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + 3,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
  const auto fresh = rasterized(
      RasterizedSpec{.cache = cache,
                     .face = face,
                     .key = keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + 4,
                                            .sizeRaw = SIZE_600_PX,
                                            .subpixel = 0,
                                            .faceKey = FACE_KEY})});
  CHECK(fresh.location.plot == 0);
  CHECK(cache.plotEvictions() == 1);
  CHECK(!cache
             .lookup(keyOf(KeyOfSpec{.glyphId = FIRST_LETTER,
                                     .sizeRaw = SIZE_600_PX,
                                     .subpixel = 0,
                                     .faceKey = FACE_KEY}))
             .has_value());
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + 1,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
  CHECK(cache
            .lookup(keyOf(KeyOfSpec{.glyphId = FIRST_LETTER + 3,
                                    .sizeRaw = SIZE_600_PX,
                                    .subpixel = 0,
                                    .faceKey = FACE_KEY}))
            .has_value());
}

TEST_CASE("a miss lands in the hot plot with room, and the cold plot below it "
          "stays cold")
{
  auto cache = makeCache(MOBILE_ATLAS_CONFIG);
  auto face = loadTestFace();
  cache.beginFrame();
  CHECK(rasterized(
            RasterizedSpec{.cache = cache, .face = face, .key = churnKey(0)})
            .location.plot == 0);
  CHECK(rasterized(
            RasterizedSpec{.cache = cache, .face = face, .key = churnKey(1)})
            .location.plot == 1);
  cache.beginFrame();
  CHECK(cache.lookup(churnKey(1)).has_value());
  const auto miss =
      rasterized(RasterizedSpec{.cache = cache,
                                .face = face,
                                .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                       .sizeRaw = SIZE_16_PX,
                                                       .subpixel = 0,
                                                       .faceKey = FACE_KEY})});
  CHECK(miss.location.plot == 1);
  CHECK(cache.plotEvictions() == 0);
}

TEST_CASE(
    "alternating glyph sets that exceed the atlas evict plots and never fail")
{
  auto cache = makeCache(MOBILE_ATLAS_CONFIG);
  auto face = loadTestFace();
  for (auto cycle = std::uint32_t{0}; cycle < CHURN_CYCLES; ++cycle) {
    for (auto set = std::uint32_t{0}; set < 2; ++set) {
      cache.beginFrame();
      for (auto index = std::uint32_t{0}; index < CHURN_SET; ++index) {
        rasterized(RasterizedSpec{.cache = cache,
                                  .face = face,
                                  .key = churnKey(set * CHURN_SET + index)});
      }
    }
  }
  CHECK(cache.plotEvictions() > 0);
  CHECK(cache.rasterizations() > 2 * CHURN_SET);
  CHECK(cache.atlas().activePlotCount() == MOBILE_PLOTS);
}

TEST_CASE(
    "a single frame whose glyphs exceed the atlas reports glyph-cache-full")
{
  auto cache = makeCache(MOBILE_ATLAS_CONFIG);
  auto face = loadTestFace();
  cache.beginFrame();
  for (auto index = std::uint32_t{0}; index < MOBILE_PLOTS; ++index) {
    rasterized(
        RasterizedSpec{.cache = cache, .face = face, .key = churnKey(index)});
  }
  REQUIRE(cache.atlas().activePlotCount() == MOBILE_PLOTS);
  const auto overflow = cache.lookupOrRasterize(face, churnKey(MOBILE_PLOTS));
  REQUIRE(!overflow.has_value());
  CHECK(nacar::is(overflow.error(), nacar::text_errors::GLYPH_CACHE_FULL));
  CHECK(cache.plotEvictions() == 0);
}

TEST_CASE("takeUploads reports the plot a glyph was written into")
{
  auto cache = makeCache(DESKTOP_ATLAS_CONFIG);
  auto face = loadTestFace();
  rasterized(RasterizedSpec{.cache = cache,
                            .face = face,
                            .key = keyOf(KeyOfSpec{.glyphId = GLYPH_A,
                                                   .sizeRaw = SIZE_16_PX,
                                                   .subpixel = 0,
                                                   .faceKey = FACE_KEY})});
  const auto uploads = cache.takeUploads();
  REQUIRE(uploads.size() == 1);
  CHECK(uploads[0].page == 0);
  CHECK(uploads[0].originX == 0);
  CHECK(uploads[0].originY == 0);
  CHECK(uploads[0].pitch == 512);
  CHECK(cache.takeUploads().empty());
}
