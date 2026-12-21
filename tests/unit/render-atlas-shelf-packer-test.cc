#include "render/atlas/shelf-packer.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <optional>

using nacar::render::PackedPosition;
using nacar::render::ShelfPacker;

namespace
{
PackedPosition placedAt(const std::optional<PackedPosition>& placed)
{
  REQUIRE(placed.has_value());
  return placed.value_or(PackedPosition{});
}
}

TEST_CASE("the first rectangle of an empty page sits at the origin")
{
  auto packer = ShelfPacker{64, 1};
  const auto placed = placedAt(packer.allocate(10, 5));
  CHECK(placed.x == 0);
  CHECK(placed.y == 0);
}

TEST_CASE("rectangles on one shelf are separated by the padding")
{
  auto packer = ShelfPacker{64, 3};
  const auto first = placedAt(packer.allocate(10, 5));
  const auto second = placedAt(packer.allocate(10, 5));
  CHECK(second.x == first.x + 10 + 3);
  CHECK(second.y == first.y);
}

TEST_CASE("the padding is kept between every pair of rectangles on one shelf")
{
  auto packer = ShelfPacker{64, 3};
  const auto first = placedAt(packer.allocate(10, 5));
  const auto second = placedAt(packer.allocate(10, 5));
  const auto third = placedAt(packer.allocate(10, 5));
  CHECK(first.x == 0);
  CHECK(second.x == 13);
  CHECK(third.x == 26);
}

TEST_CASE("heights in the same four-pixel bucket share a shelf")
{
  auto packer = ShelfPacker{64, 0};
  const auto low = placedAt(packer.allocate(10, 5));
  const auto high = placedAt(packer.allocate(10, 8));
  CHECK(low.y == 0);
  CHECK(high.y == 0);
  CHECK(high.x == 10);
}

TEST_CASE("a taller rectangle opens a new shelf below the first one")
{
  auto packer = ShelfPacker{64, 1};
  REQUIRE(packer.allocate(10, 5).has_value());
  const auto tall = placedAt(packer.allocate(10, 9));
  CHECK(tall.x == 0);
  CHECK(tall.y == 8 + 1);
}

TEST_CASE("a rectangle exactly as wide as the page fits on an empty shelf")
{
  auto packer = ShelfPacker{64, 5};
  const auto placed = placedAt(packer.allocate(64, 4));
  CHECK(placed.x == 0);
  CHECK(placed.y == 0);
}

TEST_CASE("a rectangle that is one pixel too wide for the rest of a shelf "
          "opens a new shelf")
{
  auto packer = ShelfPacker{32, 0};
  REQUIRE(packer.allocate(20, 4).has_value());
  const auto second = placedAt(packer.allocate(13, 4));
  CHECK(second.x == 0);
  CHECK(second.y == 4);
}

TEST_CASE("the last column that fits on a shelf is used")
{
  auto packer = ShelfPacker{32, 0};
  REQUIRE(packer.allocate(20, 4).has_value());
  const auto second = placedAt(packer.allocate(12, 4));
  CHECK(second.x == 20);
  CHECK(second.y == 0);
}

TEST_CASE("a rectangle taller than the free height of the page is refused")
{
  auto packer = ShelfPacker{32, 0};
  REQUIRE(packer.allocate(4, 28).has_value());
  CHECK_FALSE(packer.allocate(4, 8).has_value());
}

TEST_CASE("a rectangle the height of the page fills it")
{
  auto packer = ShelfPacker{32, 0};
  const auto placed = placedAt(packer.allocate(4, 32));
  CHECK(placed.y == 0);
  CHECK_FALSE(packer.allocate(1, 1).has_value());
}

TEST_CASE("a rectangle with a zero side or larger than the page is refused "
          "without changing the page")
{
  auto packer = ShelfPacker{16, 0};
  CHECK_FALSE(packer.allocate(0, 4).has_value());
  CHECK_FALSE(packer.allocate(4, 0).has_value());
  CHECK_FALSE(packer.allocate(17, 4).has_value());
  CHECK_FALSE(packer.allocate(4, 17).has_value());
  const auto placed = placedAt(packer.allocate(16, 16));
  CHECK(placed.x == 0);
  CHECK(placed.y == 0);
}

TEST_CASE("a full page refuses every further request")
{
  auto packer = ShelfPacker{16, 0};
  REQUIRE(packer.allocate(16, 16).has_value());
  CHECK_FALSE(packer.allocate(1, 1).has_value());
  CHECK_FALSE(packer.allocate(16, 16).has_value());
}

TEST_CASE("reset makes the whole page available again from the origin")
{
  auto packer = ShelfPacker{16, 0};
  REQUIRE(packer.allocate(16, 16).has_value());
  packer.reset();
  const auto placed = placedAt(packer.allocate(16, 16));
  CHECK(placed.x == 0);
  CHECK(placed.y == 0);
}

TEST_CASE("a rectangle may end flush with the bottom edge, after the padding "
          "below the shelf above")
{
  auto packer = ShelfPacker{16, 4};
  REQUIRE(packer.allocate(16, 8).has_value());
  const auto flush = placedAt(packer.allocate(16, 4));
  CHECK(flush.y == 8 + 4);
  CHECK_FALSE(packer.allocate(1, 1).has_value());
}

TEST_CASE("glyph-sized rectangles of similar height fill a page above seventy "
          "percent")
{
  constexpr auto SIZE = std::uint32_t{256};
  auto packer = ShelfPacker{SIZE, 1};
  auto used = std::uint64_t{0};
  for (auto index = 0U; index < 100000U; ++index) {
    const auto glyphWidth = 6U + (index * 7U) % 9U;
    const auto glyphHeight = 10U + (index * 5U) % 7U;
    if (!packer.allocate(glyphWidth, glyphHeight).has_value()) {
      break;
    }
    used += static_cast<std::uint64_t>(glyphWidth) * glyphHeight;
  }
  CHECK(static_cast<double>(used) / (SIZE * SIZE) > 0.70);
}
