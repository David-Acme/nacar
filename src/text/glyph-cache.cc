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
constexpr std::size_t SLOTS_PER_PLOT = 2048;
constexpr std::size_t MAX_TABLE_SLOTS = std::size_t{1} << 17U;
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
                             .plot = entry.plot,
                             .x = entry.x,
                             .y = entry.y,
                             .width = entry.width,
                             .height = entry.height},
                     .bearingX = entry.bearingX,
                     .bearingY = entry.bearingY};
}

std::size_t slotsFor(std::uint32_t activePlots)
{
  auto slots = MIN_SLOTS;
  while (slots < static_cast<std::size_t>(activePlots) * SLOTS_PER_PLOT) {
    slots *= 2;
  }
  return slots;
}
}

Result<GlyphCache> GlyphCache::create(const render::AtlasConfig& config)
{
  auto atlas = render::Atlas::create(config);
  if (!atlas.has_value()) {
    return tl::unexpected<Error>{atlas.error()};
  }
  return GlyphCache{std::move(atlas).value()};
}

GlyphCache::GlyphCache(render::Atlas&& atlas)
    : atlas_{std::move(atlas)}, slots_(MIN_SLOTS), mask_{MIN_SLOTS - 1}
{
}

void GlyphCache::beginFrame() noexcept
{
  atlas_.beginFrame();
}

std::optional<CachedGlyph> GlyphCache::lookup(const GlyphKey& key)
{
  const auto index = findSlot(key);
  if (index == slots_.size()) {
    return std::nullopt;
  }
  const auto& entry = slots_[index];
  if (entry.page != EMPTY_PAGE) {
    atlas_.touch(entry.page, entry.plot);
  }
  return toCached(entry);
}

Result<CachedGlyph> GlyphCache::lookupOrRasterize(FontFace& face,
                                                  const GlyphKey& key)
{
  if (const auto hit = lookup(key)) {
    return *hit;
  }
  const auto rasterized =
      rasterizeGlyph(RasterizeGlyphParams{.face = face,
                                          .glyphId = key.glyphId,
                                          .sizePx =
                                              static_cast<double>(key.sizeRaw) /
                                              SIZE_UNITS_PER_PIXEL,
                                          .subpixelX = key.subpixel},
                     scratch_);
  if (!rasterized.has_value()) {
    return tl::unexpected<Error>{rasterized.error()};
  }
  ++rasterizations_;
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
                      .bearingX = scratch_.bearingX,
                      .bearingY = scratch_.bearingY,
                      .page = EMPTY_PAGE,
                      .plot = 0,
                      .subpixel = static_cast<std::uint8_t>(key.subpixel),
                      .occupied = 1};
  if (scratch_.width == 0 || scratch_.height == 0) {
    insert(entry);
    return toCached(entry);
  }
  const auto activeBefore = atlas_.activePlotCount();
  auto location = allocateSpace(scratch_.width, scratch_.height);
  if (!location.has_value()) {
    scratch_.bytes = std::vector<std::uint8_t>{};
    return tl::unexpected<Error>{location.error()};
  }
  const auto written =
      atlas_.write(location.value(),
                   render::AtlasBitmap{.pitch = scratch_.pitch,
                                       .pixels = scratch_.bytes});
  if (!written.has_value()) {
    return tl::unexpected<Error>{written.error()};
  }
  entry.page = static_cast<std::uint8_t>(location->page);
  entry.plot = static_cast<std::uint8_t>(location->plot);
  entry.x = static_cast<std::uint16_t>(location->x);
  entry.y = static_cast<std::uint16_t>(location->y);
  entry.width = static_cast<std::uint16_t>(location->width);
  entry.height = static_cast<std::uint16_t>(location->height);
  if (atlas_.activePlotCount() != activeBefore) {
    growForActivePlots();
  }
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

std::uint64_t GlyphCache::plotEvictions() const noexcept
{
  return plotEvictions_;
}

std::uint64_t GlyphCache::rasterizations() const noexcept
{
  return rasterizations_;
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

void GlyphCache::place(const GlyphCacheEntry& entry)
{
  auto index = static_cast<std::size_t>(hashKey(keyOf(entry))) & mask_;
  while (slots_[index].occupied != 0) {
    index = (index + 1) & mask_;
  }
  slots_[index] = entry;
}

void GlyphCache::insert(const GlyphCacheEntry& entry)
{
  place(entry);
  ++count_;
}

void GlyphCache::eraseAt(std::size_t index)
{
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
}

void GlyphCache::dropPlot(std::uint32_t page, std::uint32_t plot)
{
  auto index = std::size_t{0};
  while (index < slots_.size()) {
    if (slots_[index].occupied != 0 && slots_[index].page == page &&
        slots_[index].plot == plot) {
      eraseAt(index);
    }
    else {
      ++index;
    }
  }
}

bool GlyphCache::evictLeastRecentlyUsedPlot()
{
  const auto victim = atlas_.evictLeastRecentlyUsedPlot();
  if (!victim.has_value()) {
    return false;
  }
  dropPlot(victim->page, victim->plot);
  ++plotEvictions_;
  return true;
}

void GlyphCache::growForActivePlots()
{
  const auto wanted = slotsFor(atlas_.activePlotCount());
  if (wanted > slots_.size()) {
    rehash(wanted);
  }
}

void GlyphCache::rehash(std::size_t slots)
{
  const auto previous =
      std::exchange(slots_, std::vector<GlyphCacheEntry>(slots));
  mask_ = slots - 1;
  for (const auto& entry : previous) {
    if (entry.occupied != 0) {
      place(entry);
    }
  }
}

Result<void> GlyphCache::makeTableRoom()
{
  while (count_ * LOAD_LIMIT_DENOMINATOR >=
         slots_.size() * LOAD_LIMIT_NUMERATOR) {
    if (evictLeastRecentlyUsedPlot()) {
      continue;
    }
    if (slots_.size() >= MAX_TABLE_SLOTS) {
      return fail(text_errors::GLYPH_CACHE_FULL);
    }
    rehash(slots_.size() * 2);
  }
  return {};
}

Result<render::AtlasLocation> GlyphCache::allocateSpace(std::uint32_t width,
                                                        std::uint32_t height)
{
  auto location = atlas_.allocate(width, height);
  if (!location.has_value() &&
      nacar::is(location.error(), render_errors::ATLAS_FULL)) {
    if (!evictLeastRecentlyUsedPlot()) {
      return fail(text_errors::GLYPH_CACHE_FULL);
    }
    location = atlas_.allocate(width, height);
  }
  return location;
}
}
