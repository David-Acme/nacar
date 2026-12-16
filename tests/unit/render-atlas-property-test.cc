#include "property-generators.hxx"
#include "property.hxx"
#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"
#include "render/atlas/shelf-packer.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <string>
#include <vector>

using nacar::render::Atlas;
using nacar::render::AtlasConfig;
using nacar::render::AtlasLocation;
using nacar::render::ShelfPacker;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;

namespace
{
constexpr auto PACKER_SEED = std::uint64_t{0x5EED0001};
constexpr auto ATLAS_SEED = std::uint64_t{0x5EED0002};
constexpr auto MAX_REQUESTS = std::size_t{200};

struct Extent
{
  std::uint32_t width;
  std::uint32_t height;
};

struct Placed
{
  std::uint32_t page;
  std::uint32_t x;
  std::uint32_t y;
  std::uint32_t width;
  std::uint32_t height;
  std::uint32_t padding;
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
  std::vector<Extent> requests;
};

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

std::vector<Extent> randomRequests(Random& random, std::uint32_t size)
{
  const auto count = 1 + random.below(MAX_REQUESTS);
  auto requests = std::vector<Extent>{};
  requests.reserve(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    requests.push_back(Extent{.width = randomSide(random, size),
                              .height = randomSide(random, size)});
  }
  return requests;
}

PackerCase randomPackerCase(Random& random)
{
  const auto size = std::uint32_t{16} << random.below(6);
  const auto padding = static_cast<std::uint32_t>(random.below(5));
  return PackerCase{.size = size,
                    .padding = padding,
                    .requests = randomRequests(random, size)};
}

AtlasCase randomAtlasCase(Random& random)
{
  const auto pageSize = std::uint32_t{256} << random.below(3);
  return AtlasCase{.config =
                       AtlasConfig{.pageSize = pageSize,
                                   .maxPages = 1 + static_cast<std::uint32_t>(
                                                       random.below(4)),
                                   .padding = static_cast<std::uint32_t>(
                                       random.below(5))},
                   .requests = randomRequests(random, pageSize)};
}

std::optional<std::string> describe(const char* what, const Placed& placed)
{
  return std::string{what} + " on page " + std::to_string(placed.page) +
         " at (" + std::to_string(placed.x) + ", " + std::to_string(placed.y) +
         ") size " + std::to_string(placed.width) + "x" +
         std::to_string(placed.height);
}

bool separated(const Placed& left, const Placed& right)
{
  const auto padding = left.padding;
  return left.x + left.width + padding <= right.x ||
         right.x + right.width + padding <= left.x ||
         left.y + left.height + padding <= right.y ||
         right.y + right.height + padding <= left.y;
}

std::optional<std::string> checkPackerCase(const PackerCase& input)
{
  auto packer = ShelfPacker{input.size, input.padding};
  auto placed = std::vector<Placed>{};
  for (const auto& request : input.requests) {
    const auto position = packer.allocate(request.width, request.height);
    if (!position.has_value()) {
      continue;
    }
    const auto rect = Placed{.page = 0,
                             .x = position->x,
                             .y = position->y,
                             .width = request.width,
                             .height = request.height,
                             .padding = input.padding};
    if (rect.x + rect.width > input.size || rect.y + rect.height > input.size) {
      return describe("out of bounds", rect);
    }
    for (const auto& other : placed) {
      if (!separated(rect, other)) {
        return describe("overlap or missing padding", rect);
      }
    }
    placed.push_back(rect);
  }
  return std::nullopt;
}

std::optional<std::string> checkAtlasCase(const AtlasCase& input)
{
  auto atlas = Atlas::create(input.config);
  if (!atlas.has_value()) {
    return std::string{"configuration rejected"};
  }
  auto placed = std::vector<Placed>{};
  for (const auto& request : input.requests) {
    const auto location = atlas->allocate(request.width, request.height);
    if (!location.has_value()) {
      const auto tooLarge = request.width > input.config.pageSize ||
                            request.height > input.config.pageSize;
      if (tooLarge) {
        if (!nacar::is(location.error(),
                       nacar::render_errors::ATLAS_TOO_LARGE)) {
          return std::string{"expected too large"};
        }
        continue;
      }
      if (!nacar::is(location.error(), nacar::render_errors::ATLAS_FULL)) {
        return std::string{"unexpected allocation error"};
      }
      if (atlas->pageCount() != input.config.maxPages) {
        return std::string{"full reported before every page was in use"};
      }
      continue;
    }
    const auto& found = location.value();
    if (found.width == 0 || found.height == 0) {
      continue;
    }
    if (found.page >= atlas->pageCount() ||
        found.page >= input.config.maxPages) {
      return std::string{"page index out of range"};
    }
    const auto rect = Placed{.page = found.page,
                             .x = found.x,
                             .y = found.y,
                             .width = found.width,
                             .height = found.height,
                             .padding = input.config.padding};
    if (rect.x + rect.width > input.config.pageSize ||
        rect.y + rect.height > input.config.pageSize) {
      return describe("out of bounds", rect);
    }
    for (const auto& other : placed) {
      if (other.page == rect.page && !separated(rect, other)) {
        return describe("overlap or missing padding", rect);
      }
    }
    placed.push_back(rect);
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

TEST_CASE("every atlas page keeps its rectangles apart and inside the page")
{
  checkProperty(PropertySpec{.name = "atlas placement",
                             .seed = ATLAS_SEED,
                             .generate = randomAtlasCase,
                             .check = checkAtlasCase});
}
