#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"
#include "text-test-font.hxx"
#include "text/font-errors.hxx"
#include "text/font-face.hxx"
#include "text/glyph-cache-errors.hxx"
#include "text/glyph-cache.hxx"
#include "text/rasterize-glyph.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <span>
#include <utility>
#include <vector>

using nacar::render::AtlasConfig;
using nacar::render::AtlasLocation;
using nacar::render::AtlasUpload;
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
constexpr std::uint32_t SIZE_12_5_PX = 800;
constexpr std::uint32_t SIZE_16_PX = 16 * 64;
constexpr std::uint32_t SIZE_300_PX = 300 * 64;
constexpr std::uint32_t SIZE_400_PX = 400 * 64;
constexpr std::uint32_t FACE_KEY = 7;

FontFace loadTestFace()
{
  auto face = FontFace::load(nacar::test::textTestFontBytes(), 0);
  REQUIRE(face.has_value());
  return std::move(face).value();
}

GlyphCache makeCache(AtlasConfig config)
{
  auto cache = GlyphCache::create(config);
  REQUIRE(cache.has_value());
  return std::move(cache).value();
}

GlyphKey keyOf(std::uint32_t glyphId, std::uint32_t sizeRaw,
               std::uint32_t subpixel = 0, std::uint32_t faceKey = FACE_KEY)
{
  return GlyphKey{.faceKey = faceKey,
                  .glyphId = glyphId,
                  .sizeRaw = sizeRaw,
                  .subpixel = subpixel};
}

CachedGlyph rasterized(GlyphCache& cache, FontFace& face, const GlyphKey& key)
{
  auto glyph = cache.lookupOrRasterize(face, key);
  REQUIRE(glyph.has_value());
  return glyph.value();
}

std::vector<std::uint8_t> readLocation(std::span<const AtlasUpload> uploads,
                                       const AtlasLocation& location)
{
  auto bytes = std::vector<std::uint8_t>{};
  for (const auto& upload : uploads) {
    if (upload.page != location.page) {
      continue;
    }
    for (auto row = std::uint32_t{0}; row < location.height; ++row) {
      const auto start =
          (static_cast<std::size_t>(location.y) + row) * upload.pitch +
          location.x;
      bytes.insert(bytes.end(),
                   upload.pixels.begin() + static_cast<std::ptrdiff_t>(start),
                   upload.pixels.begin() +
                       static_cast<std::ptrdiff_t>(start + location.width));
    }
  }
  return bytes;
}
}

TEST_CASE("a cache is created from a valid atlas configuration only")
{
  CHECK(GlyphCache::create(AtlasConfig{.pageSize = 2048, .maxPages = 4})
            .has_value());
  const auto rejected =
      GlyphCache::create(AtlasConfig{.pageSize = 300, .maxPages = 4});
  REQUIRE_FALSE(rejected.has_value());
  CHECK(
      nacar::is(rejected.error(), nacar::render_errors::ATLAS_CONFIG_INVALID));
}

TEST_CASE(
    "a lookup before rasterizing misses and a hit returns the same location")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  const auto key = keyOf(GLYPH_A, SIZE_16_PX);
  CHECK_FALSE(cache.lookup(key).has_value());
  const auto first = rasterized(cache, face, key);
  const auto hit = cache.lookup(key);
  REQUIRE(hit.has_value());
  CHECK(hit->location.page == first.location.page);
  CHECK(hit->location.x == first.location.x);
  CHECK(hit->location.y == first.location.y);
  CHECK(hit->location.width == first.location.width);
  CHECK(hit->location.height == first.location.height);
  CHECK(hit->bearingX == first.bearingX);
  CHECK(hit->bearingY == first.bearingY);
  CHECK(cache.entryCount() == 1);
}

TEST_CASE("a glyph is rasterized once and then served from the cache")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  const auto key = keyOf(GLYPH_A, SIZE_16_PX);
  const auto first = rasterized(cache, face, key);
  const auto second = rasterized(cache, face, key);
  CHECK(second.location.x == first.location.x);
  CHECK(second.location.y == first.location.y);
  CHECK(cache.entryCount() == 1);
}

TEST_CASE("a different face key is a different glyph")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  static_cast<void>(rasterized(cache, face, keyOf(GLYPH_A, SIZE_16_PX)));
  CHECK_FALSE(
      cache.lookup(keyOf(GLYPH_A, SIZE_16_PX, 0, FACE_KEY + 1)).has_value());
}

TEST_CASE(
    "the four subpixel buckets of a glyph are four entries with four bitmaps")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  auto locations = std::vector<AtlasLocation>{};
  for (auto subpixel = std::uint32_t{0}; subpixel < 4; ++subpixel) {
    locations.push_back(
        rasterized(cache, face, keyOf(GLYPH_V, SIZE_16_PX, subpixel)).location);
  }
  CHECK(cache.entryCount() == 4);
  const auto uploads = cache.takeUploads();
  for (auto left = std::size_t{0}; left < locations.size(); ++left) {
    for (auto right = left + 1; right < locations.size(); ++right) {
      CHECK(readLocation(uploads, locations[left]) !=
            readLocation(uploads, locations[right]));
    }
  }
}

TEST_CASE("the size is a 26.6 key, so 12 px and 12.5 px are different entries")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  const auto twelve = rasterized(cache, face, keyOf(GLYPH_A, SIZE_12_PX));
  const auto twelveHalf = rasterized(cache, face, keyOf(GLYPH_A, SIZE_12_5_PX));
  CHECK(cache.entryCount() == 2);
  CHECK(cache.lookup(keyOf(GLYPH_A, SIZE_12_PX)).has_value());
  CHECK(cache.lookup(keyOf(GLYPH_A, SIZE_12_5_PX)).has_value());
  CHECK((twelve.location.x != twelveHalf.location.x ||
         twelve.location.y != twelveHalf.location.y));
}

TEST_CASE("the space glyph is cached as a zero-size entry that never touches "
          "the atlas")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 256, .maxPages = 1});
  const auto space = rasterized(cache, face, keyOf(GLYPH_SPACE, SIZE_16_PX));
  CHECK(space.location.page == NO_PAGE);
  CHECK(space.location.width == 0);
  CHECK(space.location.height == 0);
  CHECK(cache.atlas().pageCount() == 0);
  CHECK(cache.takeUploads().empty());
  const auto hit = cache.lookup(keyOf(GLYPH_SPACE, SIZE_16_PX));
  REQUIRE(hit.has_value());
  CHECK(hit->location.width == 0);
}

TEST_CASE("the uploaded bytes are the rasterized bitmap")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  const auto glyph = rasterized(cache, face, keyOf(GLYPH_A, SIZE_16_PX, 2));
  const auto bitmap = nacar::text::rasterizeGlyph(
      nacar::text::RasterizeGlyphParams{.face = face,
                                        .glyphId = GLYPH_A,
                                        .sizePx = 16.0,
                                        .subpixelX = 2});
  REQUIRE(bitmap.has_value());
  CHECK(readLocation(cache.takeUploads(), glyph.location) ==
        bitmap.value().bytes);
}

TEST_CASE("a rasterizing error is returned and stores nothing")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 512, .maxPages = 2});
  const auto bad =
      GENERATE(std::pair<GlyphKey, int>{keyOf(428, SIZE_16_PX), 0},
               std::pair<GlyphKey, int>{keyOf(GLYPH_A, SIZE_16_PX, 4), 1},
               std::pair<GlyphKey, int>{keyOf(GLYPH_A, 0), 2});
  const auto result = cache.lookupOrRasterize(face, bad.first);
  REQUIRE_FALSE(result.has_value());
  const auto& expected = bad.second == 0 ? nacar::font_errors::UNKNOWN_GLYPH
                         : bad.second == 1
                             ? nacar::font_errors::INVALID_SUBPIXEL
                             : nacar::font_errors::INVALID_SIZE;
  CHECK(nacar::is(result.error(), expected));
  CHECK(cache.entryCount() == 0);
  CHECK(cache.atlas().pageCount() == 0);
}

TEST_CASE(
    "a glyph bigger than a page is reported as too large and stores nothing")
{
  auto face = loadTestFace();
  auto cache = makeCache(AtlasConfig{.pageSize = 256, .maxPages = 2});
  const auto result =
      cache.lookupOrRasterize(face, keyOf(GLYPH_A, SIZE_400_PX));
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::render_errors::ATLAS_TOO_LARGE));
  CHECK(cache.entryCount() == 0);
}

TEST_CASE("the least recently used page is evicted and its glyphs are dropped")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 2, .padding = 0});
  const auto onPageZero = keyOf(GLYPH_A, SIZE_300_PX, 0);
  const auto onPageOne = keyOf(GLYPH_A, SIZE_300_PX, 1);
  const auto needsSpace = keyOf(GLYPH_A, SIZE_300_PX, 2);

  cache.beginFrame();
  REQUIRE(rasterized(cache, face, onPageZero).location.page == 0);
  REQUIRE(rasterized(cache, face, onPageOne).location.page == 1);

  cache.beginFrame();
  REQUIRE(cache.lookup(onPageOne).has_value());

  cache.beginFrame();
  const auto fresh = rasterized(cache, face, needsSpace);
  CHECK(fresh.location.page == 0);
  CHECK_FALSE(cache.lookup(onPageZero).has_value());
  const auto kept = cache.lookup(onPageOne);
  REQUIRE(kept.has_value());
  CHECK(kept->location.page == 1);
  CHECK(cache.entryCount() == 2);
  CHECK(cache.pageEvictions() == 1);
}

TEST_CASE("a page used in the current frame is never evicted")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 2, .padding = 0});
  const auto first = keyOf(GLYPH_A, SIZE_300_PX, 0);
  const auto second = keyOf(GLYPH_A, SIZE_300_PX, 1);
  cache.beginFrame();
  REQUIRE(rasterized(cache, face, first).location.page == 0);
  REQUIRE(rasterized(cache, face, second).location.page == 1);

  cache.beginFrame();
  REQUIRE(cache.lookup(first).has_value());
  REQUIRE(cache.lookup(second).has_value());
  const auto blocked =
      cache.lookupOrRasterize(face, keyOf(GLYPH_A, SIZE_300_PX, 2));
  REQUIRE_FALSE(blocked.has_value());
  CHECK(nacar::is(blocked.error(), nacar::text_errors::GLYPH_CACHE_FULL));
  CHECK(cache.lookup(first).has_value());
  CHECK(cache.lookup(second).has_value());
  CHECK(cache.entryCount() == 2);
}

TEST_CASE("a full atlas with every page in use reports the glyph cache as full")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 1, .padding = 0});
  cache.beginFrame();
  static_cast<void>(rasterized(cache, face, keyOf(GLYPH_A, SIZE_300_PX, 0)));
  const auto blocked =
      cache.lookupOrRasterize(face, keyOf(GLYPH_A, SIZE_300_PX, 1));
  REQUIRE_FALSE(blocked.has_value());
  CHECK(nacar::is(blocked.error(), nacar::text_errors::GLYPH_CACHE_FULL));
}

TEST_CASE("the table keeps the load below three quarters and evicts a page to "
          "make room")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 1, .padding = 0});
  CHECK(cache.slotCount() == 256);
  cache.beginFrame();
  const auto glyph = keyOf(GLYPH_A, SIZE_16_PX);
  static_cast<void>(rasterized(cache, face, glyph));
  cache.beginFrame();
  for (auto index = std::uint32_t{0}; index < 191; ++index) {
    static_cast<void>(
        rasterized(cache, face,
                   keyOf(GLYPH_SPACE, SIZE_16_PX, 0, index + 100)));
  }
  CHECK(cache.entryCount() == 192);
  static_cast<void>(
      rasterized(cache, face, keyOf(GLYPH_SPACE, SIZE_16_PX, 0, 1000)));
  CHECK_FALSE(cache.lookup(glyph).has_value());
  CHECK(cache.entryCount() == 192);
}

TEST_CASE("a table full of zero-size entries with no page to evict reports the "
          "glyph cache as full")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 1, .padding = 0});
  for (auto index = std::uint32_t{0}; index < 192; ++index) {
    static_cast<void>(
        rasterized(cache, face, keyOf(GLYPH_SPACE, SIZE_16_PX, 0, index)));
  }
  const auto blocked =
      cache.lookupOrRasterize(face, keyOf(GLYPH_SPACE, SIZE_16_PX, 0, 900));
  REQUIRE_FALSE(blocked.has_value());
  CHECK(nacar::is(blocked.error(), nacar::text_errors::GLYPH_CACHE_FULL));
  CHECK(cache.entryCount() == 192);
}

TEST_CASE(
    "every entry of an evicted page is removed and the other pages keep theirs")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 2, .padding = 0});
  const auto bigA = keyOf(GLYPH_A, SIZE_300_PX, 0);
  const auto bigB = keyOf(GLYPH_A, SIZE_300_PX, 1);
  const auto bigC = keyOf(GLYPH_A, SIZE_300_PX, 2);
  auto smallKeys = std::vector<GlyphKey>{};
  cache.beginFrame();
  REQUIRE(rasterized(cache, face, bigA).location.page == 0);
  for (auto glyph = std::uint32_t{2}; glyph < 32; ++glyph) {
    smallKeys.push_back(keyOf(glyph, SIZE_12_PX));
    REQUIRE(rasterized(cache, face, smallKeys.back()).location.page == 0);
  }
  REQUIRE(rasterized(cache, face, bigB).location.page == 1);
  cache.beginFrame();
  REQUIRE(cache.lookup(bigB).has_value());
  cache.beginFrame();
  const auto replacement = rasterized(cache, face, bigC);
  CHECK(replacement.location.page == 0);
  CHECK_FALSE(cache.lookup(bigA).has_value());
  for (const auto& key : smallKeys) {
    CHECK_FALSE(cache.lookup(key).has_value());
  }
  const auto kept = cache.lookup(bigB);
  REQUIRE(kept.has_value());
  CHECK(kept->location.page == 1);
  CHECK(cache.lookup(bigC).has_value());
  CHECK(cache.entryCount() == 2);
}

TEST_CASE(
    "a lookup never returns an entry that differs only in its subpixel bucket")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 512, .maxPages = 1, .padding = 0});
  cache.beginFrame();
  for (auto index = std::uint32_t{0}; index < 700; ++index) {
    static_cast<void>(
        rasterized(cache, face, keyOf(GLYPH_SPACE, SIZE_16_PX, 0, index)));
  }
  for (auto index = std::uint32_t{0}; index < 700; ++index) {
    CHECK_FALSE(
        cache.lookup(keyOf(GLYPH_SPACE, SIZE_16_PX, 1, index)).has_value());
  }
}

TEST_CASE("entries that stay in a crowded table are found after a page's "
          "entries are removed")
{
  auto face = loadTestFace();
  auto cache =
      makeCache(AtlasConfig{.pageSize = 256, .maxPages = 1, .padding = 0});
  const auto bigA = keyOf(GLYPH_A, SIZE_300_PX, 0);
  const auto bigB = keyOf(GLYPH_A, SIZE_300_PX, 1);
  cache.beginFrame();
  REQUIRE(rasterized(cache, face, bigA).location.page == 0);
  for (auto glyph = std::uint32_t{2}; glyph < 32; ++glyph) {
    REQUIRE(rasterized(cache, face, keyOf(glyph, SIZE_12_PX)).location.page ==
            0);
  }
  for (auto index = std::uint32_t{0}; index < 100; ++index) {
    static_cast<void>(
        rasterized(cache, face, keyOf(GLYPH_SPACE, SIZE_16_PX, 0, index)));
  }
  cache.beginFrame();
  REQUIRE(rasterized(cache, face, bigB).location.page == 0);
  CHECK_FALSE(cache.lookup(bigA).has_value());
  for (auto glyph = std::uint32_t{2}; glyph < 32; ++glyph) {
    CHECK_FALSE(cache.lookup(keyOf(glyph, SIZE_12_PX)).has_value());
  }
  for (auto index = std::uint32_t{0}; index < 100; ++index) {
    const auto space = cache.lookup(keyOf(GLYPH_SPACE, SIZE_16_PX, 0, index));
    REQUIRE(space.has_value());
    CHECK(space->location.width == 0);
  }
  CHECK(cache.entryCount() == 101);
}
