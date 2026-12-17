#include "frame/frame-paint.hxx"
#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{
namespace render = nacar::render;
namespace support = nacar::render_test;
using nacar::frame::paintFull;
using nacar::frame::paintRegions;
using nacar::frame::RegionPaint;

constexpr std::uint32_t SIZE = 8;

render::DisplayList translucentSquare()
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 0,
                                                        .y = 0,
                                                        .width = 8,
                                                        .height = 8},
                                            support::color(200, 100, 50, 128),
                                            support::everything()));
  return list;
}

std::vector<std::byte> bytesOf(const support::Canvas& canvas)
{
  return canvas.pixels;
}

}

TEST_CASE("a region is cleared before it is painted, and bytes outside the "
          "regions keep their values",
          "[frame][paint]")
{
  const auto list = translucentSquare();
  auto reference = support::makeCanvas(SIZE, SIZE);
  REQUIRE(paintFull(list, support::targetOf(reference)).has_value());
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = bytesOf(canvas);
  const auto regions = std::vector<render::PixelRect>{
      render::PixelRect{.x = 2, .y = 2, .width = 3, .height = 3}};

  REQUIRE(paintRegions(RegionPaint{.list = list,
                                   .target = support::targetOf(canvas),
                                   .regions = regions})
              .has_value());

  for (std::uint32_t y = 0; y < SIZE; ++y) {
    for (std::uint32_t x = 0; x < SIZE; ++x) {
      const auto inside = x >= 2 && x < 5 && y >= 2 && y < 5;
      if (inside) {
        CHECK(support::pixelAt(
                  support::PixelAtSpec{.canvas = canvas, .x = x, .y = y}) ==
              support::pixelAt(
                  support::PixelAtSpec{.canvas = reference, .x = x, .y = y}));
      }
      else {
        const auto offset = (static_cast<std::size_t>(y) * SIZE + x) * 4U;
        CHECK(canvas.pixels[offset] == before[offset]);
        CHECK(canvas.pixels[offset + 3U] == before[offset + 3U]);
      }
    }
  }
}

TEST_CASE("a whole-surface region paint is the same as a full paint",
          "[frame][paint]")
{
  const auto list = translucentSquare();
  auto full = support::makeCanvas(SIZE, SIZE);
  auto regional = support::makeCanvas(SIZE, SIZE);
  REQUIRE(paintFull(list, support::targetOf(full)).has_value());
  const auto whole = std::vector<render::PixelRect>{
      render::PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}};

  REQUIRE(paintRegions(RegionPaint{.list = list,
                                   .target = support::targetOf(regional),
                                   .regions = whole})
              .has_value());

  CHECK(bytesOf(full) == bytesOf(regional));
}

TEST_CASE("a region that leaves the target is clipped to it", "[frame][paint]")
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto untouched =
      support::pixelAt(support::PixelAtSpec{.canvas = canvas, .x = 3, .y = 3});
  const auto cleared =
      support::pixelAt(support::PixelAtSpec{.canvas = canvas, .x = 2, .y = 2});
  const auto regions = std::vector<render::PixelRect>{
      render::PixelRect{.x = -3, .y = -3, .width = 6, .height = 6}};

  REQUIRE(paintRegions(RegionPaint{.list = render::DisplayList{},
                                   .target = support::targetOf(canvas),
                                   .regions = regions})
              .has_value());

  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 2, .y = 2}) ==
        std::array<std::uint8_t, 4>{});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 3, .y = 3}) ==
        untouched);
  CHECK(cleared != std::array<std::uint8_t, 4>{});
}

TEST_CASE("a negative region size is an error and leaves the target unchanged",
          "[frame][paint]")
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = bytesOf(canvas);
  const auto regions = std::vector<render::PixelRect>{
      render::PixelRect{.x = 1, .y = 1, .width = -2, .height = 2}};

  const auto result =
      paintRegions(RegionPaint{.list = translucentSquare(),
                               .target = support::targetOf(canvas),
                               .regions = regions});

  CHECK(!result.has_value());
  CHECK(bytesOf(canvas) == before);
}

TEST_CASE("a target whose stride cannot hold a row is an error before any "
          "byte is written",
          "[frame][paint]")
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = bytesOf(canvas);
  auto target = support::targetOf(canvas);
  target.stride = 8;
  const auto whole = std::vector<render::PixelRect>{
      render::PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}};

  const auto result = paintRegions(RegionPaint{.list = translucentSquare(),
                                               .target = target,
                                               .regions = whole});

  CHECK(!result.has_value());
  CHECK(bytesOf(canvas) == before);
}

TEST_CASE("a display list that refers to a missing record is an error before "
          "any byte is written",
          "[frame][paint]")
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = bytesOf(canvas);
  auto list = render::DisplayList{};
  list.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::rect,
      .index = 5,
  });

  const auto result = paintFull(list, support::targetOf(canvas));

  CHECK(!result.has_value());
  CHECK(bytesOf(canvas) == before);
}

TEST_CASE("a region wholly outside the target succeeds and changes no byte",
          "[frame][paint]")
{
  const auto list = translucentSquare();
  auto canvas = support::makeCanvas(SIZE, SIZE);
  REQUIRE(paintFull(list, support::targetOf(canvas)).has_value());
  const auto before = bytesOf(canvas);
  const auto outside = std::array<render::PixelRect, 3>{
      render::PixelRect{.x = -100, .y = 0, .width = 10, .height = 8},
      render::PixelRect{.x = static_cast<std::int32_t>(SIZE),
                        .y = 0,
                        .width = 10,
                        .height = 8},
      render::PixelRect{.x = 0, .y = -100, .width = 8, .height = 10},
  };

  const auto result = paintRegions(RegionPaint{
      .list = list,
      .target = support::targetOf(canvas),
      .regions = outside,
  });

  REQUIRE(result.has_value());
  CHECK(bytesOf(canvas) == before);
}
