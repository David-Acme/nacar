#include "property-generators.hxx"
#include "property.hxx"
#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"
#include "render/atlas/shelf-packer.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using nacar::render::Atlas;
using nacar::render::AtlasConfig;
using nacar::render::NO_PAGE;
using nacar::render::ShelfPacker;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;

namespace
{
constexpr auto PACKER_SEED = std::uint64_t{0x5EED0001};
constexpr auto ATLAS_SEED = std::uint64_t{0x5EED0002};
constexpr auto MAX_PACKER_REQUESTS = std::size_t{200};
constexpr auto MAX_OPERATIONS = std::size_t{300};
constexpr auto MODEL_PAGES = std::size_t{4};
constexpr auto MODEL_PLOTS_PER_PAGE = std::size_t{16};
constexpr auto TOO_LARGE_ONE_IN = std::uint64_t{10};

enum class OperationKind : std::uint8_t
{
  allocate,
  beginFrame,
  touch,
  evict
};

struct Extent
{
  std::uint32_t width;
  std::uint32_t height;
};

struct Placed
{
  std::uint32_t x;
  std::uint32_t y;
  std::uint32_t width;
  std::uint32_t height;
};

struct Gap
{
  Placed first;
  Placed second;
  std::uint32_t padding;
};

struct Operation
{
  OperationKind kind;
  std::uint32_t width;
  std::uint32_t height;
  std::uint64_t pick;
};

struct PackerCase
{
  std::uint32_t size;
  std::uint32_t padding;
  std::vector<Extent> requests;
};

struct AtlasCase
{
  AtlasConfig config;
  std::vector<Operation> operations;
};

struct PlotModel
{
  bool active = false;
  std::uint64_t stamp = 0;
  std::uint32_t generation = 0;
};

struct LiveRect
{
  std::uint32_t page;
  std::uint32_t plot;
  Placed rect;
};

bool separated(const Gap& gap)
{
  const auto& a = gap.first;
  const auto& b = gap.second;
  return a.x + a.width + gap.padding <= b.x ||
         b.x + b.width + gap.padding <= a.x ||
         a.y + a.height + gap.padding <= b.y ||
         b.y + b.height + gap.padding <= a.y;
}

std::uint32_t randomSide(Random& random, std::uint32_t size)
{
  switch (random.below(6)) {
    case 0:
      return 1;
    case 1:
      return size;
    case 2:
      return size - 1;
    case 3:
      return 4 * static_cast<std::uint32_t>(random.between(1, size / 4));
    case 4:
      return 4 * static_cast<std::uint32_t>(random.between(1, size / 4)) + 1;
    default:
      return static_cast<std::uint32_t>(random.between(1, size));
  }
}

PackerCase randomPackerCase(Random& random)
{
  const auto size = std::uint32_t{16} << random.below(6);
  const auto count = 1 + random.below(MAX_PACKER_REQUESTS);
  auto requests = std::vector<Extent>{};
  requests.reserve(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    requests.push_back(Extent{.width = randomSide(random, size),
                              .height = randomSide(random, size)});
  }
  return PackerCase{.size = size,
                    .padding = static_cast<std::uint32_t>(random.below(5)),
                    .requests = std::move(requests)};
}

Operation randomOperation(Random& random, std::uint32_t plotSize)
{
  const auto roll = random.below(100);
  if (roll < 60) {
    const auto tooLarge = random.below(TOO_LARGE_ONE_IN) == 0;
    const auto width = tooLarge ? plotSize + 1 : randomSide(random, plotSize);
    const auto height = randomSide(random, plotSize);
    return Operation{.kind = OperationKind::allocate,
                     .width = width,
                     .height = height,
                     .pick = 0};
  }
  if (roll < 75) {
    return Operation{.kind = OperationKind::beginFrame,
                     .width = 0,
                     .height = 0,
                     .pick = 0};
  }
  if (roll < 90) {
    return Operation{.kind = OperationKind::touch,
                     .width = 0,
                     .height = 0,
                     .pick = random.next()};
  }
  return Operation{.kind = OperationKind::evict,
                   .width = 0,
                   .height = 0,
                   .pick = 0};
}

AtlasCase randomAtlasCase(Random& random)
{
  const auto pageSize = std::uint32_t{256} << random.below(4);
  const auto plotSize = pageSize >> random.below(3);
  const auto count = 1 + random.below(MAX_OPERATIONS);
  auto operations = std::vector<Operation>{};
  operations.reserve(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    operations.push_back(randomOperation(random, plotSize));
  }
  return AtlasCase{.config =
                       AtlasConfig{.pageSize = pageSize,
                                   .maxPages = 1 + static_cast<std::uint32_t>(
                                                       random.below(4)),
                                   .padding = static_cast<std::uint32_t>(
                                       random.below(5)),
                                   .plotSize = plotSize},
                   .operations = std::move(operations)};
}

std::optional<std::string> checkPackerCase(const PackerCase& input)
{
  auto packer = ShelfPacker{input.size, input.padding};
  auto placed = std::vector<Placed>{};
  for (const auto& request : input.requests) {
    const auto found = packer.allocate(request.width, request.height);
    if (!found.has_value()) {
      continue;
    }
    const auto rect = Placed{.x = found->x,
                             .y = found->y,
                             .width = request.width,
                             .height = request.height};
    if (rect.x + rect.width > input.size || rect.y + rect.height > input.size) {
      return std::string{"packer placed a rectangle outside its size"};
    }
    for (const auto& other : placed) {
      if (!separated(
              Gap{.first = rect, .second = other, .padding = input.padding})) {
        return std::string{"packer overlap or missing padding"};
      }
    }
    placed.push_back(rect);
  }
  return std::nullopt;
}

std::optional<std::string> checkAtlasCase(const AtlasCase& input)
{
  auto created = Atlas::create(input.config);
  if (!created.has_value()) {
    return std::string{"configuration rejected"};
  }
  auto atlas = std::move(created).value();
  const auto plotSize = input.config.plotSize;
  const auto plotsPerRow = input.config.pageSize / plotSize;
  const auto plotsPerPage = plotsPerRow * plotsPerRow;
  const auto plotCapacity = input.config.maxPages * plotsPerPage;
  auto models =
      std::array<std::array<PlotModel, MODEL_PLOTS_PER_PAGE>, MODEL_PAGES>{};
  auto live = std::vector<LiveRect>{};
  auto frame = std::uint64_t{1};
  auto activeCount = std::uint32_t{0};

  for (const auto& operation : input.operations) {
    switch (operation.kind) {
      case OperationKind::allocate: {
        const auto location = atlas.allocate(operation.width, operation.height);
        if (operation.width == 0 || operation.height == 0) {
          if (!location.has_value() || location->page != NO_PAGE) {
            return std::string{
                "zero-size request was not answered with no page"};
          }
          break;
        }
        if (operation.width > plotSize || operation.height > plotSize) {
          if (location.has_value() ||
              !nacar::is(location.error(),
                         nacar::render_errors::ATLAS_TOO_LARGE)) {
            return std::string{"request larger than a plot was not too large"};
          }
          break;
        }
        if (!location.has_value()) {
          if (!nacar::is(location.error(), nacar::render_errors::ATLAS_FULL)) {
            return std::string{"unexpected allocation error"};
          }
          if (activeCount != plotCapacity) {
            return std::string{"full reported before every plot was in use"};
          }
          break;
        }
        const auto& found = location.value();
        if (found.page >= input.config.maxPages || found.plot >= plotsPerPage) {
          return std::string{"plot index out of range"};
        }
        const auto originX = (found.plot % plotsPerRow) * plotSize;
        const auto originY = (found.plot / plotsPerRow) * plotSize;
        if (found.x < originX || found.y < originY) {
          return std::string{"rectangle starts before its plot"};
        }
        const auto rect = Placed{.x = found.x - originX,
                                 .y = found.y - originY,
                                 .width = found.width,
                                 .height = found.height};
        if (rect.x + rect.width > plotSize || rect.y + rect.height > plotSize) {
          return std::string{"rectangle leaves its plot"};
        }
        for (const auto& other : live) {
          if (other.page == found.page && other.plot == found.plot &&
              !separated(Gap{.first = rect,
                             .second = other.rect,
                             .padding = input.config.padding})) {
            return std::string{"overlap or missing padding inside a plot"};
          }
        }
        auto& model = models.at(found.page).at(found.plot);
        if (!model.active) {
          model.active = true;
          ++activeCount;
        }
        model.stamp = frame;
        live.push_back(
            LiveRect{.page = found.page, .plot = found.plot, .rect = rect});
        break;
      }
      case OperationKind::beginFrame:
        atlas.beginFrame();
        ++frame;
        break;
      case OperationKind::touch: {
        if (live.empty()) {
          break;
        }
        const auto& target = live[operation.pick % live.size()];
        atlas.touch(target.page, target.plot);
        models.at(target.page).at(target.plot).stamp = frame;
        break;
      }
      case OperationKind::evict: {
        auto stale = false;
        auto minimum = std::uint64_t{0};
        for (auto page = std::uint32_t{0}; page < atlas.pageCount(); ++page) {
          for (auto plot = std::size_t{0}; plot < plotsPerPage; ++plot) {
            const auto& model = models.at(page).at(plot);
            if (model.active && model.stamp < frame &&
                (!stale || model.stamp < minimum)) {
              stale = true;
              minimum = model.stamp;
            }
          }
        }
        const auto victim = atlas.evictLeastRecentlyUsedPlot();
        if (!victim.has_value()) {
          if (stale) {
            return std::string{"a stale plot was not offered for eviction"};
          }
          break;
        }
        if (!stale) {
          return std::string{"a plot used in the current frame was evicted"};
        }
        auto& model = models.at(victim->page).at(victim->plot);
        if (!model.active || model.stamp != minimum) {
          return std::string{
              "eviction did not pick the least recently used plot"};
        }
        if (victim->generation != model.generation + 1) {
          return std::string{"generation did not advance on eviction"};
        }
        ++model.generation;
        model.stamp = frame;
        std::erase_if(live, [&](const LiveRect& entry) {
          return entry.page == victim->page && entry.plot == victim->plot;
        });
        break;
      }
    }
    if (atlas.activePlotCount() != activeCount) {
      return std::string{"active plot count disagrees with the model"};
    }
    if (atlas.pixelBytes() !=
        static_cast<std::size_t>(activeCount) * plotSize * plotSize) {
      return std::string{"pixel bytes disagree with the active plots"};
    }
    for (auto page = std::uint32_t{0}; page < atlas.pageCount(); ++page) {
      for (auto plot = std::uint32_t{0}; plot < plotsPerPage; ++plot) {
        if (atlas.plotGeneration(page, plot) !=
            models.at(page).at(plot).generation) {
          return std::string{"plot generation disagrees with the model"};
        }
      }
    }
  }
  return std::nullopt;
}
}

TEST_CASE(
    "the shelf packer never overlaps or leaves a page, and keeps the padding")
{
  checkProperty(PropertySpec{.name = "shelf packer placement",
                             .seed = PACKER_SEED,
                             .generate = randomPackerCase,
                             .check = checkPackerCase});
}

TEST_CASE("every plot keeps its rectangles apart and inside the plot, and only "
          "the least recently used stale plot is evicted")
{
  checkProperty(PropertySpec{.name = "atlas plots",
                             .seed = ATLAS_SEED,
                             .generate = randomAtlasCase,
                             .check = checkAtlasCase});
}
