#include "frame/repaint-rects.hxx"
#include "render/paint.hxx"
#include "scene/geometry.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/layout/layout-tree.hxx>
#include <span>
#include <vector>

namespace
{
using nacar::Frame;
using nacar::frame::MAX_REPAINT_RECTS;
using nacar::frame::RepaintInput;
using nacar::frame::repaintRects;
using nacar::render::PixelRect;

constexpr auto SURFACE = PixelRect{.x = 0, .y = 0, .width = 100, .height = 80};

bool samePixels(const PixelRect& first, const PixelRect& second)
{
  return first.x == second.x && first.y == second.y &&
         first.width == second.width && first.height == second.height;
}

std::vector<PixelRect> repaint(const std::vector<Frame>& damage)
{
  auto rects = std::vector<PixelRect>{};
  repaintRects(RepaintInput{.damage = std::span<const Frame>{damage},
                            .surface = SURFACE},
               rects);
  return rects;
}
}

TEST_CASE("no damage gives no repaint rectangles", "[frame][repaint]")
{
  CHECK(repaint({}).empty());
}

TEST_CASE("a fractional damage rectangle rounds outward to whole pixels",
          "[frame][repaint]")
{
  const auto rects =
      repaint({Frame{.x = 10.2F, .y = 3.5F, .width = 2.0F, .height = 1.0F}});

  REQUIRE(rects.size() == 1U);
  CHECK(samePixels(rects[0],
                   PixelRect{.x = 10, .y = 3, .width = 3, .height = 2}));
}

TEST_CASE("a damage rectangle is clipped to the surface and dropped when "
          "nothing of it lies on the surface",
          "[frame][repaint]")
{
  const auto rects = repaint({
      Frame{.x = -5.0F, .y = -5.0F, .width = 10.0F, .height = 10.0F},
      Frame{.x = 200.0F, .y = 0.0F, .width = 10.0F, .height = 10.0F},
      Frame{.x = 5.0F, .y = 5.0F, .width = 0.0F, .height = 3.0F},
  });

  REQUIRE(rects.size() == 1U);
  CHECK(
      samePixels(rects[0], PixelRect{.x = 0, .y = 0, .width = 5, .height = 5}));
}

TEST_CASE("a non-finite damage rectangle repaints the whole surface",
          "[frame][repaint]")
{
  const auto rects = repaint({Frame{
      .x = std::numeric_limits<float>::quiet_NaN(),
      .y = 0.0F,
      .width = 4.0F,
      .height = 4.0F,
  }});

  REQUIRE(rects.size() == 1U);
  CHECK(samePixels(rects[0], SURFACE));
}

TEST_CASE("exactly MAX_REPAINT_RECTS disjoint rectangles are kept one by one",
          "[frame][repaint][merge]")
{
  auto damage = std::vector<Frame>{};
  for (auto index = std::size_t{0}; index < MAX_REPAINT_RECTS; ++index) {
    damage.push_back(Frame{.x = static_cast<float>(index * 10U),
                           .y = 0.0F,
                           .width = 5.0F,
                           .height = 5.0F});
  }

  const auto rects = repaint(damage);

  REQUIRE(rects.size() == MAX_REPAINT_RECTS);
  for (auto index = std::size_t{0}; index < MAX_REPAINT_RECTS; ++index) {
    CHECK(rects[index].x == static_cast<std::int32_t>(index * 10U));
  }
}

TEST_CASE("one rectangle more than MAX_REPAINT_RECTS collapses to their union",
          "[frame][repaint][merge]")
{
  auto damage = std::vector<Frame>{};
  for (auto index = std::size_t{0}; index <= MAX_REPAINT_RECTS; ++index) {
    damage.push_back(Frame{.x = static_cast<float>(index * 10U),
                           .y = static_cast<float>(index),
                           .width = 5.0F,
                           .height = 5.0F});
  }

  const auto rects = repaint(damage);

  REQUIRE(rects.size() == 1U);
  CHECK(samePixels(rects[0], PixelRect{.x = 0,
                                       .y = 0,
                                       .width = static_cast<std::int32_t>(
                                           MAX_REPAINT_RECTS * 10U + 5U),
                                       .height = static_cast<std::int32_t>(
                                           MAX_REPAINT_RECTS + 5U)}));
}

TEST_CASE("the repaint list is replaced on each call and keeps its capacity",
          "[frame][repaint]")
{
  auto rects = std::vector<PixelRect>{};
  const auto first = std::vector<Frame>{
      Frame{.x = 0.0F, .y = 0.0F, .width = 2.0F, .height = 2.0F},
      Frame{.x = 50.0F, .y = 0.0F, .width = 2.0F, .height = 2.0F},
  };
  repaintRects(RepaintInput{.damage = first, .surface = SURFACE}, rects);
  const auto capacity = rects.capacity();
  const auto none = std::vector<Frame>{};
  repaintRects(RepaintInput{.damage = none, .surface = SURFACE}, rects);

  CHECK(rects.empty());
  CHECK(rects.capacity() == capacity);
}
