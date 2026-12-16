#include "scene/damage.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/layout/layout-tree.hxx>
#include <vector>

using nacar::Frame;
using nacar::scene::addDamage;
using nacar::scene::MAX_DAMAGE_RECTS;

namespace
{
Frame square(float x, float y, float size)
{
  return Frame{.x = x, .y = y, .width = size, .height = size};
}

bool isRect(const Frame& rect, float x, float y, float width, float height)
{
  return rect.x == x && rect.y == y && rect.width == width &&
         rect.height == height;
}
}

TEST_CASE("addDamage merges overlapping rectangles into their union",
          "[scene][damage]")
{
  auto rects = std::vector<Frame>{};
  addDamage(rects, square(0.0F, 0.0F, 10.0F));
  addDamage(rects, square(5.0F, 5.0F, 10.0F));
  REQUIRE(rects.size() == 1);
  CHECK(isRect(rects[0], 0.0F, 0.0F, 15.0F, 15.0F));
}

TEST_CASE("addDamage skips empty rectangles and keeps disjoint ones apart",
          "[scene][damage]")
{
  auto rects = std::vector<Frame>{};
  addDamage(rects, Frame{.x = 1.0F, .y = 1.0F, .width = 0.0F, .height = 5.0F});
  CHECK(rects.empty());
  addDamage(rects, square(0.0F, 0.0F, 10.0F));
  addDamage(rects, square(10.0F, 0.0F, 10.0F));
  CHECK(rects.size() == 2);
}

TEST_CASE("addDamage keeps up to the cap and falls back to one bounding box",
          "[scene][damage]")
{
  auto rects = std::vector<Frame>{};
  for (auto index = std::size_t{0}; index < MAX_DAMAGE_RECTS; ++index) {
    addDamage(rects, square(static_cast<float>(index) * 20.0F, 0.0F, 10.0F));
  }
  CHECK(rects.size() == MAX_DAMAGE_RECTS);

  addDamage(rects, square(500.0F, 300.0F, 10.0F));
  REQUIRE(rects.size() == 1);
  CHECK(isRect(rects[0], 0.0F, 0.0F, 510.0F, 310.0F));
}
