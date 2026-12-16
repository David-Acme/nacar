#include "render/atlas/atlas.hxx"

#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/shelf-packer.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <vector>

namespace nacar::render
{
namespace
{
constexpr std::uint32_t MIN_PAGE_SIZE = 256;
constexpr std::uint32_t MAX_PAGE_SIZE = 4096;
constexpr std::uint32_t MAX_PADDING = 32;
}

Result<Atlas> Atlas::create(const AtlasConfig& config)
{
  const auto powerOfTwo = (config.pageSize & (config.pageSize - 1U)) == 0;
  if (config.pageSize < MIN_PAGE_SIZE || config.pageSize > MAX_PAGE_SIZE ||
      !powerOfTwo || config.maxPages == 0 ||
      config.maxPages > MAX_ATLAS_PAGES || config.padding > MAX_PADDING) {
    return fail(render_errors::ATLAS_CONFIG_INVALID);
  }
  return Atlas{config};
}

Atlas::Atlas(const AtlasConfig& config) : config_{config}, uploads_{}
{
  pages_.reserve(config.maxPages);
}

Result<AtlasLocation> Atlas::allocate(std::uint32_t width, std::uint32_t height)
{
  if (width == 0 || height == 0) {
    return AtlasLocation{.page = NO_PAGE,
                         .x = 0,
                         .y = 0,
                         .width = 0,
                         .height = 0};
  }
  if (width > config_.pageSize || height > config_.pageSize) {
    return fail(render_errors::ATLAS_TOO_LARGE);
  }
  for (auto index = std::uint32_t{0}; index < pages_.size(); ++index) {
    if (const auto placed = pages_[index].packer.allocate(width, height)) {
      return AtlasLocation{.page = index,
                           .x = placed->x,
                           .y = placed->y,
                           .width = width,
                           .height = height};
    }
  }
  if (pages_.size() == config_.maxPages) {
    return fail(render_errors::ATLAS_FULL);
  }
  const auto pixelCount = static_cast<std::size_t>(config_.pageSize) *
                          static_cast<std::size_t>(config_.pageSize);
  pages_.push_back(
      Page{.packer = ShelfPacker{config_.pageSize, config_.padding},
           .pixels = std::vector<std::uint8_t>(pixelCount),
           .dirty = AtlasRect{},
           .isDirty = false});
  const auto placed = pages_.back().packer.allocate(width, height);
  if (!placed.has_value()) {
    return fail(render_errors::ATLAS_TOO_LARGE);
  }
  return AtlasLocation{.page = static_cast<std::uint32_t>(pages_.size() - 1),
                       .x = placed->x,
                       .y = placed->y,
                       .width = width,
                       .height = height};
}

Result<void> Atlas::write(const AtlasLocation& location,
                          const AtlasBitmap& bitmap)
{
  if (location.width == 0 || location.height == 0) {
    return {};
  }
  const auto rows = static_cast<std::size_t>(location.height - 1);
  const auto required = rows * bitmap.pitch + location.width;
  if (location.page >= pages_.size() ||
      location.x + location.width > config_.pageSize ||
      location.y + location.height > config_.pageSize ||
      bitmap.pitch < location.width || bitmap.pixels.size() < required) {
    return fail(render_errors::ATLAS_INVALID_WRITE);
  }
  auto& page = pages_[location.page];
  const auto stride = static_cast<std::size_t>(config_.pageSize);
  for (auto row = std::uint32_t{0}; row < location.height; ++row) {
    const auto source =
        bitmap.pixels.subspan(static_cast<std::size_t>(row) * bitmap.pitch,
                              location.width);
    const auto target =
        std::span{page.pixels}.subspan((static_cast<std::size_t>(location.y) +
                                        row) * stride +
                                           location.x,
                                       location.width);
    std::ranges::copy(source, target.begin());
  }
  if (!page.isDirty) {
    page.dirty = AtlasRect{.x = location.x,
                           .y = location.y,
                           .width = location.width,
                           .height = location.height};
    page.isDirty = true;
    return {};
  }
  const auto left = std::min(page.dirty.x, location.x);
  const auto top = std::min(page.dirty.y, location.y);
  const auto right =
      std::max(page.dirty.x + page.dirty.width, location.x + location.width);
  const auto bottom =
      std::max(page.dirty.y + page.dirty.height, location.y + location.height);
  page.dirty = AtlasRect{.x = left,
                         .y = top,
                         .width = right - left,
                         .height = bottom - top};
  return {};
}

Result<void> Atlas::clearPage(std::uint32_t page)
{
  if (page >= pages_.size()) {
    return fail(render_errors::ATLAS_INVALID_PAGE);
  }
  pages_[page].packer.reset();
  pages_[page].isDirty = false;
  return {};
}

std::span<const AtlasUpload> Atlas::takeUploads()
{
  const auto slots = std::span<AtlasUpload>{uploads_};
  auto count = std::size_t{0};
  for (auto index = std::uint32_t{0}; index < pages_.size(); ++index) {
    auto& page = pages_[index];
    if (page.isDirty) {
      slots[count] = AtlasUpload{.page = index,
                                 .dirty = page.dirty,
                                 .pitch = config_.pageSize,
                                 .pixels = page.pixels};
      ++count;
      page.isDirty = false;
    }
  }
  return std::span<const AtlasUpload>{uploads_}.first(count);
}

const AtlasConfig& Atlas::config() const noexcept
{
  return config_;
}

std::uint32_t Atlas::pageCount() const noexcept
{
  return static_cast<std::uint32_t>(pages_.size());
}
}
