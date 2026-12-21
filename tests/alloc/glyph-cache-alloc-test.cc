#include "allocation-counter.hxx"
#include "glyphCacheAllocFonts.hxx"
#include "render/atlas/atlas.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/glyph-cache.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

using nacar::render::DESKTOP_ATLAS_CONFIG;
using nacar::render::MOBILE_ATLAS_CONFIG;
using nacar::test::allocationCount;
using nacar::text::FontFace;
using nacar::text::GlyphCache;
using nacar::text::GlyphKey;

namespace
{
constexpr std::uint32_t FACE_KEY = 7;
constexpr std::uint32_t FIRST_GLYPH = 2;
constexpr std::uint32_t GLYPH_COUNT = 40;
constexpr std::uint32_t SIZE_16_PX = 16 * 64;
constexpr std::uint32_t FRESH_GLYPH = 100;
constexpr std::size_t ROUNDS = 1000;
constexpr std::array<std::uint32_t, 14> CHURN_LETTERS = {34, 35, 36, 37, 38,
                                                         39, 40, 41, 44, 45,
                                                         46, 47, 48, 49};
constexpr std::uint32_t CHURN_SET = 9;
constexpr std::uint32_t CHURN_FIRST_SIZE = 620 * 64;
constexpr std::uint32_t CHURN_SECOND_SIZE = 640 * 64;
constexpr std::size_t WARM_FRAMES = 8;
constexpr std::size_t MEASURED_FRAMES = 20;

std::span<const std::byte> testFontBytes()
{
  for (const auto& file : nacar::test::glyphCacheAllocFonts()) {
    if (file.name == std::string_view{"nacar-test-sans.ttf"}) {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

struct KeyOfSpec
{
  std::uint32_t glyphId = 0;
  std::uint32_t sizeRaw = 0;
  std::uint32_t subpixel = 0;
};

GlyphKey keyOf(KeyOfSpec spec)
{
  const auto [glyphId, sizeRaw, subpixel] = spec;
  return GlyphKey{.faceKey = FACE_KEY,
                  .glyphId = glyphId,
                  .sizeRaw = sizeRaw,
                  .subpixel = subpixel};
}

GlyphKey churnKey(std::uint32_t index)
{
  const auto letter = CHURN_LETTERS.at(index % CHURN_LETTERS.size());
  const auto sizeRaw =
      index < CHURN_LETTERS.size() ? CHURN_FIRST_SIZE : CHURN_SECOND_SIZE;
  return keyOf(KeyOfSpec{.glyphId = letter, .sizeRaw = sizeRaw, .subpixel = 0});
}

FontFace loadTestFace()
{
  auto face = FontFace::load(testFontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}

GlyphCache createCache(const nacar::render::AtlasConfig& config)
{
  auto cache = GlyphCache::create(config);
  REQUIRE(cache.has_value());
  return std::move(cache).value();
}

GlyphCache warmedCache(FontFace& face)
{
  auto cache = createCache(DESKTOP_ATLAS_CONFIG);
  for (auto glyph = FIRST_GLYPH; glyph < FIRST_GLYPH + GLYPH_COUNT; ++glyph) {
    for (auto subpixel = std::uint32_t{0}; subpixel < 4; ++subpixel) {
      REQUIRE(
          cache
              .lookupOrRasterize(face, keyOf(KeyOfSpec{.glyphId = glyph,
                                                       .sizeRaw = SIZE_16_PX,
                                                       .subpixel = subpixel}))
              .has_value());
    }
  }
  static_cast<void>(cache.takeUploads());
  return cache;
}

struct ChurnFrameSpec
{
  GlyphCache& cache;
  FontFace& face;
  std::size_t frame = 0;
};

std::size_t churnFrame(ChurnFrameSpec spec)
{
  const auto [cache, face, frame] = spec;
  cache.beginFrame();
  const auto first = frame % 2 == 0 ? std::uint32_t{0} : CHURN_SET;
  auto found = std::size_t{0};
  for (auto index = first; index < first + CHURN_SET; ++index) {
    if (cache.lookupOrRasterize(face, churnKey(index)).has_value()) {
      ++found;
    }
  }
  static_cast<void>(cache.takeUploads());
  return found;
}
}

TEST_CASE("the allocation counter sees a heap allocation")
{
  const volatile std::size_t sizeHint = 16;
  const auto before = allocationCount();
  const auto probe = std::vector<int>(sizeHint);
  const int* volatile sink = probe.data();
  const auto counted = allocationCount() - before;
  CHECK(probe.size() == 16);
  CHECK(sink == probe.data());
  CHECK(counted >= 1);
}

TEST_CASE("a steady-state hit allocates nothing")
{
  auto face = loadTestFace();
  auto cache = warmedCache(face);
  auto hits = std::size_t{0};
  const auto before = allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    for (auto glyph = FIRST_GLYPH; glyph < FIRST_GLYPH + GLYPH_COUNT; ++glyph) {
      if (cache
              .lookup(keyOf(KeyOfSpec{.glyphId = glyph,
                                      .sizeRaw = SIZE_16_PX,
                                      .subpixel = 0}))
              .has_value()) {
        ++hits;
      }
    }
  }
  const auto allocations = allocationCount() - before;
  CHECK(hits == ROUNDS * GLYPH_COUNT);
  CHECK(allocations == 0);
}

TEST_CASE("takeUploads allocates nothing when a page was written")
{
  auto face = loadTestFace();
  auto cache = warmedCache(face);
  static_cast<void>(
      cache.lookupOrRasterize(face, keyOf(KeyOfSpec{.glyphId = FRESH_GLYPH,
                                                    .sizeRaw = SIZE_16_PX,
                                                    .subpixel = 0})));
  const auto before = allocationCount();
  const auto uploads = cache.takeUploads();
  const auto allocations = allocationCount() - before;
  CHECK(uploads.size() == 1);
  CHECK(allocations == 0);
}

TEST_CASE("takeUploads allocates nothing when no page is dirty")
{
  auto face = loadTestFace();
  auto cache = warmedCache(face);
  auto empty = std::size_t{0};
  const auto before = allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    if (cache.takeUploads().empty()) {
      ++empty;
    }
  }
  const auto allocations = allocationCount() - before;
  CHECK(empty == ROUNDS);
  CHECK(allocations == 0);
}

TEST_CASE("a frame of hits and an upload take allocates nothing")
{
  auto face = loadTestFace();
  auto cache = warmedCache(face);
  auto hits = std::size_t{0};
  const auto before = allocationCount();
  for (auto round = std::size_t{0}; round < ROUNDS; ++round) {
    cache.beginFrame();
    for (auto glyph = FIRST_GLYPH; glyph < FIRST_GLYPH + GLYPH_COUNT; ++glyph) {
      if (cache
              .lookup(keyOf(KeyOfSpec{.glyphId = glyph,
                                      .sizeRaw = SIZE_16_PX,
                                      .subpixel = 0}))
              .has_value()) {
        ++hits;
      }
    }
    static_cast<void>(cache.takeUploads());
  }
  const auto allocations = allocationCount() - before;
  CHECK(hits == ROUNDS * GLYPH_COUNT);
  CHECK(allocations == 0);
}

TEST_CASE("a steady-state churn frame allocates nothing")
{
  auto face = loadTestFace();
  auto cache = createCache(MOBILE_ATLAS_CONFIG);
  for (auto frame = std::size_t{0}; frame < WARM_FRAMES; ++frame) {
    REQUIRE(churnFrame(
                ChurnFrameSpec{.cache = cache, .face = face, .frame = frame}) ==
            CHURN_SET);
  }
  const auto evictionsBefore = cache.plotEvictions();
  const auto rasterizationsBefore = cache.rasterizations();
  auto found = std::size_t{0};
  const auto before = allocationCount();
  for (auto frame = WARM_FRAMES; frame < WARM_FRAMES + MEASURED_FRAMES;
       ++frame) {
    found += churnFrame(
        ChurnFrameSpec{.cache = cache, .face = face, .frame = frame});
  }
  const auto allocations = allocationCount() - before;
  const auto evictions = cache.plotEvictions() - evictionsBefore;
  const auto rasterizations = cache.rasterizations() - rasterizationsBefore;
  CHECK(found == MEASURED_FRAMES * CHURN_SET);
  CHECK(evictions > 0);
  CHECK(rasterizations > 0);
  CHECK(allocations == 0);
}
