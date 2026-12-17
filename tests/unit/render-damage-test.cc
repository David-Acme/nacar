#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace
{
namespace render = nacar::render;
namespace support = nacar::render_test;

constexpr std::uint32_t SIZE = 32;

support::Canvas blankCanvas()
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  std::ranges::fill(canvas.pixels, std::byte{0});
  return canvas;
}

render::DisplayList mixedList(const std::array<std::uint8_t, 16>& alpha)
{
  auto list = render::DisplayList{};
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 6,
                                                  .y = 6,
                                                  .width = 18,
                                                  .height = 18},
                               .radius = 3,
                               .offset = render::Point{.x = 2, .y = 3},
                               .blur = 4,
                               .spread = 1,
                               .color = support::color(0, 0, 0, 170),
                               .clip = support::everything(),
                           });
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 22, .height = 22},
                         support::color(220, 60, 30, 150),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 6,
                                   .topRight = 0,
                                   .bottomRight = 6,
                                   .bottomLeft = 0};
  rect.borderWidth = 2;
  rect.borderColor = support::color(20, 90, 200, 210);
  support::addRect(list, rect);
  support::addMask(list, render::MaskRecord{
                             .x = 9,
                             .y = 9,
                             .width = 4,
                             .height = 4,
                             .stride = 4,
                             .alpha = alpha,
                             .color = support::color(30, 230, 90, 200),
                             .clip = support::everything(),
                         });
  return list;
}

std::array<std::uint8_t, 16> maskAlpha()
{
  auto alpha = std::array<std::uint8_t, 16>{};
  auto index = std::size_t{0};
  for (auto& value : alpha) {
    value = static_cast<std::uint8_t>(index * 37U + 11U);
    ++index;
  }
  return alpha;
}

struct InsideRectSpec
{
  const render::PixelRect& rect;
  std::uint32_t x = 0;
  std::uint32_t y = 0;
};

bool insideRect(InsideRectSpec spec)
{
  const auto [rect, x, y] = spec;
  const auto column = static_cast<std::int64_t>(x);
  const auto row = static_cast<std::int64_t>(y);
  const auto left = static_cast<std::int64_t>(rect.x);
  const auto top = static_cast<std::int64_t>(rect.y);
  return column >= left && column < left + rect.width && row >= top &&
         row < top + rect.height;
}

struct InsideAnySpec
{
  const std::vector<render::PixelRect>& rects;
  std::uint32_t x = 0;
  std::uint32_t y = 0;
};

bool insideAny(InsideAnySpec spec)
{
  const auto x = spec.x;
  const auto y = spec.y;
  return std::ranges::any_of(spec.rects, [x, y](const render::PixelRect& rect) {
    return insideRect(InsideRectSpec{.rect = rect, .x = x, .y = y});
  });
}

struct PaintDamageSpec
{
  const render::DisplayList& list;
  support::Canvas& canvas;
  const std::vector<render::PixelRect>& damage;
};

nacar::Result<void> paintDamage(PaintDamageSpec spec)
{
  const auto [list, canvas, damage] = spec;
  return render::paint(render::PaintRequest{
      .list = list,
      .target = support::targetOf(canvas),
      .damage = damage,
  });
}
}

TEST_CASE("an empty damage list paints nothing")
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = canvas.pixels;
  const auto alpha = maskAlpha();
  REQUIRE(paintDamage(PaintDamageSpec{.list = mixedList(alpha),
                                      .canvas = canvas,
                                      .damage = {}})
              .has_value());
  CHECK(canvas.pixels == before);
}

TEST_CASE("a zero-sized damage rectangle paints nothing")
{
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = canvas.pixels;
  const auto alpha = maskAlpha();
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 5, .y = 5, .width = 0, .height = 9},
      render::PixelRect{.x = 5, .y = 5, .width = 9, .height = 0},
  };
  REQUIRE(paintDamage(PaintDamageSpec{.list = mixedList(alpha),
                                      .canvas = canvas,
                                      .damage = damage})
              .has_value());
  CHECK(canvas.pixels == before);
}

TEST_CASE("pixels outside the damage rectangle stay byte-identical")
{
  const auto alpha = maskAlpha();
  const auto list = mixedList(alpha);
  auto full = support::makeCanvas(SIZE, SIZE);
  REQUIRE(support::paintWhole(list, full).has_value());

  auto partial = support::makeCanvas(SIZE, SIZE);
  const auto before = partial.pixels;
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 4, .y = 4, .width = 8, .height = 8}};
  REQUIRE(
      paintDamage(
          PaintDamageSpec{.list = list, .canvas = partial, .damage = damage})
          .has_value());

  for (auto y = std::uint32_t{0}; y < SIZE; ++y) {
    for (auto x = std::uint32_t{0}; x < SIZE; ++x) {
      const auto offset = (static_cast<std::size_t>(y) * SIZE + x) * 4;
      const auto same =
          std::equal(partial.pixels.begin() +
                         static_cast<std::ptrdiff_t>(offset),
                     partial.pixels.begin() +
                         static_cast<std::ptrdiff_t>(offset + 4),
                     full.pixels.begin() + static_cast<std::ptrdiff_t>(offset));
      if (insideAny(InsideAnySpec{.rects = damage, .x = x, .y = y})) {
        CHECK(same);
      }
      else {
        CHECK(std::equal(partial.pixels.begin() +
                             static_cast<std::ptrdiff_t>(offset),
                         partial.pixels.begin() +
                             static_cast<std::ptrdiff_t>(offset + 4),
                         before.begin() + static_cast<std::ptrdiff_t>(offset)));
      }
    }
  }
}

TEST_CASE(
    "the first pixel column and row past the damage rectangle are untouched")
{
  const auto alpha = maskAlpha();
  const auto list = mixedList(alpha);
  auto partial = support::makeCanvas(SIZE, SIZE);
  const auto before = partial.pixels;
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 4, .y = 4, .width = 8, .height = 8}};
  REQUIRE(
      paintDamage(
          PaintDamageSpec{.list = list, .canvas = partial, .damage = damage})
          .has_value());
  for (auto index = std::uint32_t{4}; index < 12; ++index) {
    CHECK(support::pixelAt(
              support::PixelAtSpec{.canvas = partial, .x = 12, .y = index}) ==
          support::pixelAt(
              support::PixelAtSpec{.canvas = support::Canvas{.width = SIZE,
                                                             .height = SIZE,
                                                             .pixels = before},
                                   .x = 12,
                                   .y = index}));
    CHECK(support::pixelAt(
              support::PixelAtSpec{.canvas = partial, .x = index, .y = 12}) ==
          support::pixelAt(
              support::PixelAtSpec{.canvas = support::Canvas{.width = SIZE,
                                                             .height = SIZE,
                                                             .pixels = before},
                                   .x = index,
                                   .y = 12}));
  }
}

TEST_CASE("overlapping damage rectangles blend each pixel exactly once")
{
  const auto alpha = maskAlpha();
  const auto list = mixedList(alpha);
  auto full = support::makeCanvas(SIZE, SIZE);
  REQUIRE(support::paintWhole(list, full).has_value());

  auto partial = support::makeCanvas(SIZE, SIZE);
  const auto before = partial.pixels;
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 2, .y = 2, .width = 16, .height = 16},
      render::PixelRect{.x = 10, .y = 10, .width = 16, .height = 16},
  };
  REQUIRE(
      paintDamage(
          PaintDamageSpec{.list = list, .canvas = partial, .damage = damage})
          .has_value());

  for (auto y = std::uint32_t{0}; y < SIZE; ++y) {
    for (auto x = std::uint32_t{0}; x < SIZE; ++x) {
      const auto actual = support::pixelAt(
          support::PixelAtSpec{.canvas = partial, .x = x, .y = y});
      if (insideAny(InsideAnySpec{.rects = damage, .x = x, .y = y})) {
        CHECK(actual ==
              support::pixelAt(
                  support::PixelAtSpec{.canvas = full, .x = x, .y = y}));
      }
      else {
        CHECK(actual ==
              support::pixelAt(
                  support::PixelAtSpec{.canvas =
                                           support::Canvas{.width = SIZE,
                                                           .height = SIZE,
                                                           .pixels = before},
                                       .x = x,
                                       .y = y}));
      }
    }
  }
}

TEST_CASE("a damage rectangle that reaches past the buffer is clipped to it")
{
  const auto alpha = maskAlpha();
  const auto list = mixedList(alpha);
  auto full = support::makeCanvas(SIZE, SIZE);
  REQUIRE(support::paintWhole(list, full).has_value());
  auto partial = support::makeCanvas(SIZE, SIZE);
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = -5, .y = -5, .width = 50, .height = 50}};
  REQUIRE(
      paintDamage(
          PaintDamageSpec{.list = list, .canvas = partial, .damage = damage})
          .has_value());
  CHECK(partial.pixels == full.pixels);
}

TEST_CASE("a damage rectangle that lies outside the buffer changes nothing")
{
  const auto alpha = maskAlpha();
  auto canvas = support::makeCanvas(SIZE, SIZE);
  const auto before = canvas.pixels;
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 40, .y = 40, .width = 8, .height = 8},
      render::PixelRect{.x = -20, .y = 3, .width = 8, .height = 8},
  };
  REQUIRE(paintDamage(PaintDamageSpec{.list = mixedList(alpha),
                                      .canvas = canvas,
                                      .damage = damage})
              .has_value());
  CHECK(canvas.pixels == before);
}

TEST_CASE("a damage union larger than the rect covers every pixel once")
{
  auto canvas = blankCanvas();
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 0,
                                                        .y = 0,
                                                        .width = 32,
                                                        .height = 32},
                                            support::color(255, 255, 255, 128),
                                            support::everything()));
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 0, .y = 0, .width = 32, .height = 16},
      render::PixelRect{.x = 0, .y = 8, .width = 32, .height = 24},
  };
  REQUIRE(paintDamage(
              PaintDamageSpec{.list = list, .canvas = canvas, .damage = damage})
              .has_value());
  for (auto y = std::uint32_t{0}; y < SIZE; ++y) {
    for (auto x = std::uint32_t{0}; x < SIZE; ++x) {
      CHECK(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = y}) ==
            std::array<std::uint8_t, 4>{128, 128, 128, 128});
    }
  }
}

TEST_CASE(
    "pixels left of or above an earlier damage rectangle are painted once")
{
  auto canvas = blankCanvas();
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 0,
                                                        .y = 0,
                                                        .width = 32,
                                                        .height = 32},
                                            support::color(255, 255, 255, 128),
                                            support::everything()));
  const auto damage = std::vector<render::PixelRect>{
      render::PixelRect{.x = 8, .y = 8, .width = 8, .height = 8},
      render::PixelRect{.x = 0, .y = 0, .width = SIZE, .height = SIZE},
  };
  REQUIRE(paintDamage(
              PaintDamageSpec{.list = list, .canvas = canvas, .damage = damage})
              .has_value());
  CHECK(
      support::pixelAt(
          support::PixelAtSpec{.canvas = canvas, .x = 2, .y = 12}) ==
      support::pixelAt(support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}));
  CHECK(
      support::pixelAt(
          support::PixelAtSpec{.canvas = canvas, .x = 12, .y = 2}) ==
      support::pixelAt(support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}));
  CHECK(
      support::pixelAt(
          support::PixelAtSpec{.canvas = canvas, .x = 10, .y = 10}) ==
      support::pixelAt(support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}));
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}) ==
        std::array<std::uint8_t, 4>{128, 128, 128, 128});
}
