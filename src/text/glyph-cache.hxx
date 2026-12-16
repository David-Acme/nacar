#pragma once

#include "render/atlas/atlas.hxx"
#include "text/font-face.hxx"
#include "text/rasterize-glyph.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <vector>

namespace nacar::text
{
struct GlyphKey
{
  std::uint32_t faceKey;
  std::uint32_t glyphId;
  std::uint32_t sizeRaw;
  std::uint32_t subpixel;
};

struct CachedGlyph
{
  render::AtlasLocation location;
  std::int32_t bearingX;
  std::int32_t bearingY;
};

struct GlyphCacheEntry
{
  std::uint32_t faceKey;
  std::uint32_t glyphId;
  std::uint32_t sizeRaw;
  std::uint16_t x;
  std::uint16_t y;
  std::uint16_t width;
  std::uint16_t height;
  std::int32_t bearingX;
  std::int32_t bearingY;
  std::uint8_t page;
  std::uint8_t plot;
  std::uint8_t subpixel;
  std::uint8_t occupied;
};

static_assert(sizeof(GlyphCacheEntry) <= 32);

class GlyphCache
{
public:
  static Result<GlyphCache> create(const render::AtlasConfig& config);

  void beginFrame() noexcept;
  std::optional<CachedGlyph> lookup(const GlyphKey& key);
  Result<CachedGlyph> lookupOrRasterize(FontFace& face, const GlyphKey& key);
  std::span<const render::AtlasUpload> takeUploads();

  const render::Atlas& atlas() const noexcept;
  std::size_t entryCount() const noexcept;
  std::size_t slotCount() const noexcept;
  std::uint64_t plotEvictions() const noexcept;
  std::uint64_t rasterizations() const noexcept;

private:
  explicit GlyphCache(render::Atlas&& atlas);

  std::size_t findSlot(const GlyphKey& key) const;
  void place(const GlyphCacheEntry& entry);
  void insert(const GlyphCacheEntry& entry);
  void eraseAt(std::size_t index);
  void dropPlot(std::uint32_t page, std::uint32_t plot);
  bool evictLeastRecentlyUsedPlot();
  void growForActivePlots();
  void rehash(std::size_t slots);
  Result<void> makeTableRoom();
  Result<render::AtlasLocation> allocateSpace(std::uint32_t width,
                                              std::uint32_t height);

  render::Atlas atlas_;
  GlyphBitmap scratch_{};
  std::vector<GlyphCacheEntry> slots_;
  std::size_t count_{0};
  std::size_t mask_;
  std::uint64_t plotEvictions_{0};
  std::uint64_t rasterizations_{0};
};
}
