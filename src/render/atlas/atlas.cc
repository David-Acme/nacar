#include "render/atlas/atlas.hxx"

#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/shelf-packer.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace nacar::render
{
namespace
{
constexpr std::uint32_t MIN_PAGE_SIZE = 256;
constexpr std::uint32_t MAX_PAGE_SIZE = 4096;
constexpr std::uint32_t MIN_PLOT_SIZE = 64;
constexpr std::uint32_t MAX_PADDING = 32;
constexpr std::uint32_t MAX_PLOTS_PER_ROW = 4;

struct PlotRank
{
  std::uint64_t sequence;
  std::uint32_t plot;
};

bool isPowerOfTwo(std::uint32_t value)
{
  return value != 0 && (value & (value - 1U)) == 0;
}
}

Result<Atlas> Atlas::create(const AtlasConfig& config)
{
  if (config.pageSize < MIN_PAGE_SIZE || config.pageSize > MAX_PAGE_SIZE ||
      !isPowerOfTwo(config.pageSize) || config.maxPages == 0 ||
      config.maxPages > MAX_ATLAS_PAGES || config.padding > MAX_PADDING ||
      config.plotSize < MIN_PLOT_SIZE || config.plotSize > config.pageSize ||
      !isPowerOfTwo(config.plotSize) ||
      config.pageSize / config.plotSize > MAX_PLOTS_PER_ROW) {
    return fail(render_errors::ATLAS_CONFIG_INVALID);
  }
  return Atlas{config};
}

Atlas::Atlas(const AtlasConfig& config)
    : config_{config}, plotsPerRow_{config.pageSize / config.plotSize},
      plotsPerPage_{plotsPerRow_ * plotsPerRow_}, uploads_{}
{
  pages_.reserve(config.maxPages);
}

void Atlas::beginFrame() noexcept
{
  ++frame_;
}

void Atlas::activatePlot(std::uint32_t page, std::uint32_t plot)
{
  auto& target = pages_[page].plots[plot];
  target.pixels.assign(static_cast<std::size_t>(config_.plotSize) *
                           config_.plotSize,
                       0);
  target.isActive = true;
  ++activePlots_;
}

std::optional<AtlasLocation> Atlas::tryPlot(TryPlotSpec spec)
{
  const auto [page, plot, width, height] = spec;
  const auto placed = pages_[page].plots[plot].packer.allocate(width, height);
  if (!placed) {
    return std::nullopt;
  }
  touch(page, plot);
  return AtlasLocation{.page = page,
                       .plot = plot,
                       .x =
                           (plot % plotsPerRow_) * config_.plotSize + placed->x,
                       .y =
                           (plot / plotsPerRow_) * config_.plotSize + placed->y,
                       .width = width,
                       .height = height};
}

Result<AtlasLocation> Atlas::allocate(std::uint32_t width, std::uint32_t height)
{
  if (width == 0 || height == 0) {
    return AtlasLocation{.page = NO_PAGE,
                         .plot = 0,
                         .x = 0,
                         .y = 0,
                         .width = 0,
                         .height = 0};
  }
  if (width > config_.plotSize || height > config_.plotSize) {
    return fail(render_errors::ATLAS_TOO_LARGE);
  }
  for (auto page = std::uint32_t{0}; page < pages_.size(); ++page) {
    auto ranks = std::array<PlotRank, MAX_PLOTS_PER_PAGE>{};
    auto count = std::size_t{0};
    for (auto plot = std::uint32_t{0}; plot < plotsPerPage_; ++plot) {
      const auto& target = pages_[page].plots[plot];
      if (target.isActive) {
        ranks.at(count) =
            PlotRank{.sequence = target.lastUseSequence, .plot = plot};
        ++count;
      }
    }
    const auto ordered = std::span{ranks}.first(count);
    std::ranges::sort(ordered, std::ranges::greater{}, &PlotRank::sequence);
    for (const auto& rank : ordered) {
      if (const auto placed = tryPlot(TryPlotSpec{.page = page,
                                                  .plot = rank.plot,
                                                  .width = width,
                                                  .height = height})) {
        return *placed;
      }
    }
  }
  for (auto page = std::uint32_t{0}; page < pages_.size(); ++page) {
    for (auto plot = std::uint32_t{0}; plot < plotsPerPage_; ++plot) {
      if (pages_[page].plots[plot].isActive) {
        continue;
      }
      activatePlot(page, plot);
      if (const auto placed = tryPlot(TryPlotSpec{.page = page,
                                                  .plot = plot,
                                                  .width = width,
                                                  .height = height})) {
        return *placed;
      }
    }
  }
  if (pages_.size() < config_.maxPages) {
    auto plots = std::vector<Plot>{};
    plots.reserve(plotsPerPage_);
    for (auto plot = std::uint32_t{0}; plot < plotsPerPage_; ++plot) {
      plots.push_back(
          Plot{.packer = ShelfPacker{config_.plotSize, config_.padding},
               .pixels = {},
               .dirty = AtlasRect{},
               .isDirty = false,
               .isActive = false,
               .lastUsedFrame = 0,
               .lastUseSequence = 0,
               .generation = 0});
    }
    pages_.push_back(Page{.plots = std::move(plots)});
    const auto page = static_cast<std::uint32_t>(pages_.size() - 1);
    activatePlot(page, 0);
    if (const auto placed = tryPlot(TryPlotSpec{.page = page,
                                                .plot = 0,
                                                .width = width,
                                                .height = height})) {
      return *placed;
    }
  }
  return fail(render_errors::ATLAS_FULL);
}

std::optional<AtlasPlotRef> Atlas::evictLeastRecentlyUsedPlot()
{
  auto found = false;
  auto bestPage = std::uint32_t{0};
  auto bestPlot = std::uint32_t{0};
  auto bestFrame = std::uint64_t{0};
  for (auto page = std::uint32_t{0}; page < pages_.size(); ++page) {
    auto candidate = false;
    auto choice = std::uint32_t{0};
    auto choiceSequence = std::uint64_t{0};
    for (auto plot = std::uint32_t{0}; plot < plotsPerPage_; ++plot) {
      const auto& target = pages_[page].plots[plot];
      if (!target.isActive || target.lastUsedFrame >= frame_) {
        continue;
      }
      if (!candidate || target.lastUseSequence < choiceSequence) {
        candidate = true;
        choice = plot;
        choiceSequence = target.lastUseSequence;
      }
    }
    if (!candidate) {
      continue;
    }
    const auto frame = pages_[page].plots[choice].lastUsedFrame;
    if (!found || frame < bestFrame) {
      found = true;
      bestPage = page;
      bestPlot = choice;
      bestFrame = frame;
    }
  }
  if (!found) {
    return std::nullopt;
  }
  auto& victim = pages_[bestPage].plots[bestPlot];
  victim.packer.reset();
  victim.dirty = AtlasRect{};
  victim.isDirty = false;
  ++victim.generation;
  touch(bestPage, bestPlot);
  return AtlasPlotRef{.page = bestPage,
                      .plot = bestPlot,
                      .generation = victim.generation};
}

void Atlas::touch(std::uint32_t page, std::uint32_t plot) noexcept
{
  auto& target = pages_[page].plots[plot];
  target.lastUsedFrame = frame_;
  target.lastUseSequence = ++sequence_;
}

Result<void> Atlas::write(const AtlasLocation& location,
                          const AtlasBitmap& bitmap)
{
  if (location.width == 0 || location.height == 0) {
    return {};
  }
  if (location.page >= pages_.size() || location.plot >= plotsPerPage_) {
    return fail(render_errors::ATLAS_INVALID_PAGE);
  }
  const auto originX = (location.plot % plotsPerRow_) * config_.plotSize;
  const auto originY = (location.plot / plotsPerRow_) * config_.plotSize;
  if (location.x < originX || location.y < originY ||
      location.x - originX + location.width > config_.plotSize ||
      location.y - originY + location.height > config_.plotSize) {
    return fail(render_errors::ATLAS_INVALID_WRITE);
  }
  const auto rows = static_cast<std::size_t>(location.height - 1);
  const auto required = rows * bitmap.pitch + location.width;
  if (bitmap.pitch < location.width || bitmap.pixels.size() < required) {
    return fail(render_errors::ATLAS_INVALID_WRITE);
  }
  auto& plot = pages_[location.page].plots[location.plot];
  const auto stride = static_cast<std::size_t>(config_.plotSize);
  const auto localX = location.x - originX;
  const auto localY = location.y - originY;
  for (auto row = std::uint32_t{0}; row < location.height; ++row) {
    const auto source =
        bitmap.pixels.subspan(static_cast<std::size_t>(row) * bitmap.pitch,
                              location.width);
    const auto target =
        std::span{plot.pixels}.subspan((static_cast<std::size_t>(localY) +
                                        row) * stride +
                                           localX,
                                       location.width);
    std::ranges::copy(source, target.begin());
  }
  if (!plot.isDirty) {
    plot.dirty = AtlasRect{.x = localX,
                           .y = localY,
                           .width = location.width,
                           .height = location.height};
    plot.isDirty = true;
    return {};
  }
  const auto right =
      std::max(plot.dirty.x + plot.dirty.width, localX + location.width);
  const auto bottom =
      std::max(plot.dirty.y + plot.dirty.height, localY + location.height);
  plot.dirty.x = std::min(plot.dirty.x, localX);
  plot.dirty.y = std::min(plot.dirty.y, localY);
  plot.dirty.width = right - plot.dirty.x;
  plot.dirty.height = bottom - plot.dirty.y;
  return {};
}

std::span<const AtlasUpload> Atlas::takeUploads()
{
  const auto slots = std::span<AtlasUpload>{uploads_};
  auto count = std::size_t{0};
  for (auto page = std::uint32_t{0}; page < pages_.size(); ++page) {
    for (auto plot = std::uint32_t{0}; plot < plotsPerPage_; ++plot) {
      auto& state = pages_[page].plots[plot];
      if (!state.isDirty) {
        continue;
      }
      slots[count] =
          AtlasUpload{.page = page,
                      .originX = (plot % plotsPerRow_) * config_.plotSize,
                      .originY = (plot / plotsPerRow_) * config_.plotSize,
                      .dirty = state.dirty,
                      .pitch = config_.plotSize,
                      .pixels = std::span<const std::uint8_t>{state.pixels}};
      ++count;
      state.isDirty = false;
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

std::uint32_t Atlas::activePlotCount() const noexcept
{
  return activePlots_;
}

std::uint32_t Atlas::plotGeneration(std::uint32_t page,
                                    std::uint32_t plot) const noexcept
{
  return pages_[page].plots[plot].generation;
}

std::size_t Atlas::pixelBytes() const noexcept
{
  return static_cast<std::size_t>(activePlots_) * config_.plotSize *
         config_.plotSize;
}

std::span<const std::uint8_t>
Atlas::plotPixels(std::uint32_t page, std::uint32_t plot) const noexcept
{
  if (page >= pages_.size() || plot >= plotsPerPage_) {
    return {};
  }
  return pages_[page].plots[plot].pixels;
}

std::span<const std::uint8_t>
Atlas::pixelsAt(const AtlasLocation& location) const noexcept
{
  const auto pixels = plotPixels(location.page, location.plot);
  const auto originX = (location.plot % plotsPerRow_) * config_.plotSize;
  const auto originY = (location.plot / plotsPerRow_) * config_.plotSize;
  if (location.x < originX || location.y < originY ||
      location.x - originX >= config_.plotSize ||
      location.y - originY >= config_.plotSize) {
    return {};
  }
  const auto offset =
      static_cast<std::size_t>(location.y - originY) * config_.plotSize +
      static_cast<std::size_t>(location.x - originX);
  if (offset >= pixels.size()) {
    return {};
  }
  return pixels.subspan(offset);
}
}
