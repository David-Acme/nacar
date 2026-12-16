#pragma once

#include "render/atlas/shelf-packer.hxx"

#include <array>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <vector>

namespace nacar::render
{
inline constexpr std::uint32_t NO_PAGE = 0xFFFFFFFFU;
inline constexpr std::uint32_t MAX_ATLAS_PAGES = 16;

struct AtlasConfig
{
  std::uint32_t pageSize;
  std::uint32_t maxPages;
  std::uint32_t padding = 1;
};

inline constexpr AtlasConfig DESKTOP_ATLAS_CONFIG{.pageSize = 2048,
                                                  .maxPages = 4,
                                                  .padding = 1};
inline constexpr AtlasConfig MOBILE_ATLAS_CONFIG{.pageSize = 1024,
                                                 .maxPages = 4,
                                                 .padding = 1};

struct AtlasLocation
{
  std::uint32_t page;
  std::uint32_t x;
  std::uint32_t y;
  std::uint32_t width;
  std::uint32_t height;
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
  AtlasRect dirty;
  std::uint32_t pitch;
  std::span<const std::uint8_t> pixels;
};

class Atlas
{
public:
  static Result<Atlas> create(const AtlasConfig& config);

  Result<AtlasLocation> allocate(std::uint32_t width, std::uint32_t height);
  Result<void> write(const AtlasLocation& location, const AtlasBitmap& bitmap);
  Result<void> clearPage(std::uint32_t page);
  std::span<const AtlasUpload> takeUploads();

  const AtlasConfig& config() const noexcept;
  std::uint32_t pageCount() const noexcept;

private:
  struct Page
  {
    ShelfPacker packer;
    std::vector<std::uint8_t> pixels;
    AtlasRect dirty;
    bool isDirty;
  };

  explicit Atlas(const AtlasConfig& config);

  AtlasConfig config_;
  std::vector<Page> pages_;
  std::array<AtlasUpload, MAX_ATLAS_PAGES> uploads_;
};
}
