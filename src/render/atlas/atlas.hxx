#pragma once

#include "render/atlas/shelf-packer.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <vector>

namespace nacar::render
{
inline constexpr std::uint32_t NO_PAGE = 0xFFFFFFFFU;
inline constexpr std::uint32_t MAX_ATLAS_PAGES = 16;
inline constexpr std::uint32_t MAX_PLOTS_PER_PAGE = 16;
inline constexpr std::uint32_t MAX_ATLAS_PLOTS =
    MAX_ATLAS_PAGES * MAX_PLOTS_PER_PAGE;

struct AtlasConfig
{
  std::uint32_t pageSize;
  std::uint32_t maxPages;
  std::uint32_t padding = 1;
  std::uint32_t plotSize = 512;
};

inline constexpr AtlasConfig DESKTOP_ATLAS_CONFIG{.pageSize = 2048,
                                                  .maxPages = 4,
                                                  .padding = 1,
                                                  .plotSize = 512};
inline constexpr AtlasConfig MOBILE_ATLAS_CONFIG{.pageSize = 1024,
                                                 .maxPages = 4,
                                                 .padding = 1,
                                                 .plotSize = 512};

struct AtlasLocation
{
  std::uint32_t page;
  std::uint32_t plot;
  std::uint32_t x;
  std::uint32_t y;
  std::uint32_t width;
  std::uint32_t height;
};

struct AtlasPlotRef
{
  std::uint32_t page;
  std::uint32_t plot;
  std::uint32_t generation;
};

struct AtlasBitmap
{
  std::uint32_t pitch;
  std::span<const std::uint8_t> pixels;
};

struct AtlasRect
{
  std::uint32_t x;
  std::uint32_t y;
  std::uint32_t width;
  std::uint32_t height;
};

struct AtlasUpload
{
  std::uint32_t page;
  std::uint32_t originX;
  std::uint32_t originY;
  AtlasRect dirty;
  std::uint32_t pitch;
  std::span<const std::uint8_t> pixels;
};

class Atlas
{
public:
  static Result<Atlas> create(const AtlasConfig& config);

  void beginFrame() noexcept;
  Result<AtlasLocation> allocate(std::uint32_t width, std::uint32_t height);
  std::optional<AtlasPlotRef> evictLeastRecentlyUsedPlot();
  void touch(std::uint32_t page, std::uint32_t plot) noexcept;
  Result<void> write(const AtlasLocation& location, const AtlasBitmap& bitmap);
  std::span<const AtlasUpload> takeUploads();

  const AtlasConfig& config() const noexcept;
  std::uint32_t pageCount() const noexcept;
  std::uint32_t activePlotCount() const noexcept;
  std::uint32_t plotGeneration(std::uint32_t page,
                               std::uint32_t plot) const noexcept;
  std::size_t pixelBytes() const noexcept;
  std::span<const std::uint8_t> plotPixels(std::uint32_t page,
                                           std::uint32_t plot) const noexcept;
  std::span<const std::uint8_t>
  pixelsAt(const AtlasLocation& location) const noexcept;

private:
  struct Plot
  {
    ShelfPacker packer;
    std::vector<std::uint8_t> pixels;
    AtlasRect dirty;
    bool isDirty;
    bool isActive;
    std::uint64_t lastUsedFrame;
    std::uint64_t lastUseSequence;
    std::uint32_t generation;
  };

  struct Page
  {
    std::vector<Plot> plots;
  };

  explicit Atlas(const AtlasConfig& config);

  void activatePlot(std::uint32_t page, std::uint32_t plot);

  struct TryPlotSpec
  {
    std::uint32_t page = 0;
    std::uint32_t plot = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
  };

  std::optional<AtlasLocation> tryPlot(TryPlotSpec spec);

  AtlasConfig config_;
  std::uint32_t plotsPerRow_;
  std::uint32_t plotsPerPage_;
  std::uint64_t frame_{1};
  std::uint64_t sequence_{0};
  std::uint32_t activePlots_{0};
  std::vector<Page> pages_;
  std::array<AtlasUpload, MAX_ATLAS_PLOTS> uploads_;
};
}
