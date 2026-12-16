#include "text/glyph-cache.hxx"

#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"
#include "text/font-face.hxx"
#include "text/glyph-cache-errors.hxx"
#include "text/rasterize-glyph.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::text
{
namespace
{
constexpr std::uint8_t EMPTY_PAGE = 0xFF;
constexpr std::size_t MIN_SLOTS = 64;
constexpr std::uint64_t AREA_PER_SLOT = 256;
constexpr std::size_t LOAD_LIMIT_NUMERATOR = 3;
constexpr std::size_t LOAD_LIMIT_DENOMINATOR = 4;
constexpr double SIZE_UNITS_PER_PIXEL = 64.0;

std::uint32_t hashKey(const GlyphKey& key)
{
  auto hash = key.faceKey * 0x9E3779B1U ^ key.glyphId * 0x85EBCA77U ^
              key.sizeRaw * 0xC2B2AE3DU ^ key.subpixel * 0x27D4EB2FU;
  hash ^= hash >> 16U;
  hash *= 0x85EBCA6BU;
  hash ^= hash >> 13U;
  hash *= 0xC2B2AE35U;
  hash ^= hash >> 16U;
  return hash;
}

GlyphKey keyOf(const GlyphCacheEntry& entry)
{
  return GlyphKey{.faceKey = entry.faceKey,
                  .glyphId = entry.glyphId,
                  .sizeRaw = entry.sizeRaw,
                  .subpixel = entry.subpixel};
}

bool matches(const GlyphCacheEntry& entry, const GlyphKey& key)
{
  return entry.faceKey == key.faceKey && entry.glyphId == key.glyphId &&
         entry.sizeRaw == key.sizeRaw &&
         static_cast<std::uint32_t>(entry.subpixel) == key.subpixel;
}

CachedGlyph toCached(const GlyphCacheEntry& entry)
{
  return CachedGlyph{.location =
                         render::AtlasLocation{
                             .page =
                                 entry.page == EMPTY_PAGE
                                     ? render::NO_PAGE
                                     : static_cast<std::uint32_t>(entry.page),
                             .x = entry.x,
                             .y = entry.y,
                             .width = entry.width,
                             .height = entry.height},
                     .bearingX = entry.bearingX,
                     .bearingY = entry.bearingY};
}
}

Result<GlyphCache> GlyphCache::create(const render::AtlasConfig& config)
{
  auto atlas = render::Atlas::create(config);
  if (!atlas.has_value()) {
    return tl::unexpected<Error>{atlas.error()};
  }
  const auto area = static_cast<std::uint64_t>(config.maxPages) *
                    config.pageSize * config.pageSize;
  auto slots = MIN_SLOTS;
  while (static_cast<std::uint64_t>(slots) * AREA_PER_SLOT < area) {
    slots *= 2;
  }
  return GlyphCache{std::move(atlas).value(), slots};
}

GlyphCache::GlyphCache(render::Atlas&& atlas, std::size_t slotCount)
    : atlas_{std::move(atlas)}, slots_(slotCount), mask_{slotCount - 1}
{
}

void GlyphCache::beginFrame() noexcept
{
  ++frame_;
}

std::optional<CachedGlyph> GlyphCache::lookup(const GlyphKey& key)
{
  const auto index = findSlot(key);
  if (index == slots_.size()) {
    return std::nullopt;
  }
  const auto& entry = slots_[index];
  if (entry.page != EMPTY_PAGE) {
    std::span{pageFrame_}[entry.page] = frame_;
  }
  return toCached(entry);
}

Result<CachedGlyph> GlyphCache::lookupOrRasterize(FontFace& face,
                                                  const GlyphKey& key)
{
  if (const auto hit = lookup(key)) {
    return *hit;
  }
  auto bitmap = rasterizeGlyph(
      RasterizeGlyphParams{.face = face,
                           .glyphId = key.glyphId,
                           .sizePx = static_cast<double>(key.sizeRaw) /
                                     SIZE_UNITS_PER_PIXEL,
                           .subpixelX = key.subpixel});
  if (!bitmap.has_value()) {
    return tl::unexpected<Error>{bitmap.error()};
  }
  if (const auto room = makeTableRoom(); !room.has_value()) {
    return tl::unexpected<Error>{room.error()};
  }
  auto entry =
      GlyphCacheEntry{.faceKey = key.faceKey,
                      .glyphId = key.glyphId,
                      .sizeRaw = key.sizeRaw,
                      .x = 0,
                      .y = 0,
                      .width = 0,
                      .height = 0,
                      .bearingX = bitmap->bearingX,
                      .bearingY = bitmap->bearingY,
                      .page = EMPTY_PAGE,
                      .subpixel = static_cast<std::uint8_t>(key.subpixel),
                      .occupied = 1};
  if (bitmap->width == 0 || bitmap->height == 0) {
    insert(entry);
    return toCached(entry);
  }
  auto location = allocateSpace(bitmap->width, bitmap->height);
  if (!location.has_value()) {
    return tl::unexpected<Error>{location.error()};
  }
  const auto written =
      atlas_.write(location.value(),
                   render::AtlasBitmap{.pitch = bitmap->pitch,
                                       .pixels = bitmap->bytes});
  if (!written.has_value()) {
    return tl::unexpected<Error>{written.error()};
  }
  std::span{pageFrame_}[location->page] = frame_;
  entry.page = static_cast<std::uint8_t>(location->page);
  entry.x = static_cast<std::uint16_t>(location->x);
  entry.y = static_cast<std::uint16_t>(location->y);
  entry.width = static_cast<std::uint16_t>(location->width);
  entry.height = static_cast<std::uint16_t>(location->height);
  insert(entry);
  return toCached(entry);
}

std::span<const render::AtlasUpload> GlyphCache::takeUploads()
{
  return atlas_.takeUploads();
}

const render::Atlas& GlyphCache::atlas() const noexcept
{
  return atlas_;
}

std::size_t GlyphCache::entryCount() const noexcept
{
  return count_;
}

std::size_t GlyphCache::slotCount() const noexcept
{
  return slots_.size();
}

std::uint64_t GlyphCache::pageEvictions() const noexcept
{
  return evictions_;
}

std::size_t GlyphCache::findSlot(const GlyphKey& key) const
{
  auto index = static_cast<std::size_t>(hashKey(key)) & mask_;
  while (slots_[index].occupied != 0) {
    if (matches(slots_[index], key)) {
      return index;
    }
    index = (index + 1) & mask_;
  }
  return slots_.size();
}

void GlyphCache::insert(const GlyphCacheEntry& entry)
{
  auto index = static_cast<std::size_t>(hashKey(keyOf(entry))) & mask_;
  while (slots_[index].occupied != 0) {
    index = (index + 1) & mask_;
  }
  slots_[index] = entry;
  ++count_;
  if (entry.page != EMPTY_PAGE) {
    ++std::span{pageEntries_}[entry.page];
  }
}

void GlyphCache::eraseAt(std::size_t index)
{
  const auto page = slots_[index].page;
  auto hole = index;
  auto probe = (index + 1) & mask_;
  while (slots_[probe].occupied != 0) {
    const auto home =
        static_cast<std::size_t>(hashKey(keyOf(slots_[probe]))) & mask_;
    const auto stays = hole < probe ? (home > hole && home <= probe)
                                    : (home > hole || home <= probe);
    if (!stays) {
      slots_[hole] = slots_[probe];
      hole = probe;
    }
    probe = (probe + 1) & mask_;
  }
  slots_[hole].occupied = 0;
  --count_;
  if (page != EMPTY_PAGE) {
    --std::span{pageEntries_}[page];
  }
}

void GlyphCache::dropPage(std::uint32_t page)
{
  auto index = std::size_t{0};
  while (index < slots_.size()) {
    if (slots_[index].occupied != 0 && slots_[index].page == page) {
      eraseAt(index);
    }
    else {
      ++index;
    }
  }
}

bool GlyphCache::evictLeastRecentlyUsedPage()
{
  const auto entries = std::span{pageEntries_};
  const auto stamps = std::span{pageFrame_};
  auto chosen = render::NO_PAGE;
  auto oldest = std::uint64_t{0};
  for (auto page = std::uint32_t{0}; page < atlas_.pageCount(); ++page) {
    if (entries[page] == 0 || stamps[page] == frame_) {
      continue;
    }
    if (chosen == render::NO_PAGE || stamps[page] < oldest) {
      chosen = page;
      oldest = stamps[page];
    }
  }
  if (chosen == render::NO_PAGE) {
    return false;
  }
  if (!atlas_.clearPage(chosen).has_value()) {
    return false;
  }
  dropPage(chosen);
  stamps[chosen] = 0;
  ++evictions_;
  return true;
}

Result<void> GlyphCache::makeTableRoom()
{
  while (count_ * LOAD_LIMIT_DENOMINATOR >=
         slots_.size() * LOAD_LIMIT_NUMERATOR) {
    if (!evictLeastRecentlyUsedPage()) {
      return fail(text_errors::GLYPH_CACHE_FULL);
    }
  }
  return {};
}

Result<render::AtlasLocation> GlyphCache::allocateSpace(std::uint32_t width,
                                                        std::uint32_t height)
{
  auto location = atlas_.allocate(width, height);
  if (!location.has_value() &&
      nacar::is(location.error(), render_errors::ATLAS_FULL)) {
    if (!evictLeastRecentlyUsedPage()) {
      return fail(text_errors::GLYPH_CACHE_FULL);
    }
    location = atlas_.allocate(width, height);
  }
  return location;
}
}
