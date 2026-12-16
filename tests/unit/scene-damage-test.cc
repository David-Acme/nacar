#include "scene/damage.hxx"
#include "scene/geometry.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/layout/layout-tree.hxx>
#include <vector>

using nacar::Frame;
using nacar::scene::addDamage;
using nacar::scene::MAX_DAMAGE_RECTS;
using nacar::scene::Point;

namespace
{
Frame square(const Point& origin, float size)
{
  return Frame{.x = origin.x, .y = origin.y, .width = size, .height = size};
}

bool isRect(const Frame& rect, const Frame& expected)
{
  return rect.x == expected.x && rect.y == expected.y &&
         rect.width == expected.width && rect.height == expected.height;
}
}

TEST_CASE("addDamage merges overlapping rectangles into their union",
          "[scene][damage]")
{
  auto rects = std::vector<Frame>{};
  addDamage(rects, square(Point{.x = 0.0F, .y = 0.0F}, 10.0F));
  addDamage(rects, square(Point{.x = 5.0F, .y = 5.0F}, 10.0F));
  REQUIRE(rects.size() == 1);
  CHECK(isRect(rects[0],
               Frame{.x = 0.0F, .y = 0.0F, .width = 15.0F, .height = 15.0F}));
}

TEST_CASE("addDamage skips empty rectangles and keeps disjoint ones apart",
          "[scene][damage]")
{
  auto rects = std::vector<Frame>{};
  addDamage(rects, Frame{.x = 1.0F, .y = 1.0F, .width = 0.0F, .height = 5.0F});
  CHECK(rects.empty());
  addDamage(rects, square(Point{.x = 0.0F, .y = 0.0F}, 10.0F));
  addDamage(rects, square(Point{.x = 10.0F, .y = 0.0F}, 10.0F));
  CHECK(rects.size() == 2);
}

TEST_CASE("addDamage keeps up to the cap and falls back to one bounding box",
          "[scene][damage]")
{
  auto rects = std::vector<Frame>{};
  for (auto index = std::size_t{0}; index < MAX_DAMAGE_RECTS; ++index) {
    const auto offset = static_cast<float>(index) * 20.0F;
    addDamage(rects, square(Point{.x = offset, .y = 0.0F}, 10.0F));
  }
  CHECK(rects.size() == MAX_DAMAGE_RECTS);

  addDamage(rects, square(Point{.x = 500.0F, .y = 300.0F}, 10.0F));
  REQUIRE(rects.size() == 1);
  CHECK(isRect(rects[0],
               Frame{.x = 0.0F, .y = 0.0F, .width = 510.0F, .height = 310.0F}));
}
