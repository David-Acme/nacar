#include "render-canvas.hxx"
#include "render/display-list.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <utility>
#include <vector>

namespace
{
namespace render = nacar::render;
namespace support = nacar::render_test;

support::Canvas blankCanvas(std::uint32_t width, std::uint32_t height)
{
  auto canvas = support::makeCanvas(width, height);
  std::ranges::fill(canvas.pixels, std::byte{0});
  return canvas;
}

struct OpaqueSpec
{
  std::uint8_t red = 0;
  std::uint8_t green = 0;
  std::uint8_t blue = 0;
};

render::Color opaque(OpaqueSpec spec)
{
  const auto [red, green, blue] = spec;
  return support::color(red, green, blue, 255);
}

struct ClipBoxSpec
{
  float x = 0.0F;
  float y = 0.0F;
  float width = 0.0F;
  float height = 0.0F;
};

render::RoundedRect clipBox(ClipBoxSpec spec)
{
  const auto [x, y, width, height] = spec;
  return render::RoundedRect{
      .box = render::Box{.x = x, .y = y, .width = width, .height = height},
      .radii = render::Radii{},
  };
}

struct ArcCoverageSpec
{
  double centreX = 0.0;
  double centreY = 0.0;
  double radius = 0.0;
  double pixelX = 0.0;
  double pixelY = 0.0;
};

double arcCoverage(ArcCoverageSpec spec)
{
  const auto [centreX, centreY, radius, pixelX, pixelY] = spec;
  const auto distance = std::hypot(pixelX - centreX, pixelY - centreY) - radius;
  return std::clamp(0.5 - distance, 0.0, 1.0);
}

constexpr auto FNV_OFFSET_BASIS = std::uint64_t{14695981039346656037ULL};
constexpr auto FNV_PRIME = std::uint64_t{1099511628211ULL};
constexpr auto ORDINARY_CORNERS_HASH = std::uint64_t{142226439084944945ULL};

}

TEST_CASE("a pixel inside an opaque solid rect equals the fill exactly")
{
  auto canvas = support::makeCanvas(32, 32);
  const auto before = canvas.pixels;
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 4,
                                                        .y = 4,
                                                        .width = 20,
                                                        .height = 20},
                                            support::color(200, 30, 40, 255),
                                            support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 10, .y = 10}) ==
        std::array<std::uint8_t, 4>{200, 30, 40, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 4, .y = 4}) ==
        std::array<std::uint8_t, 4>{200, 30, 40, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 23, .y = 23}) ==
        std::array<std::uint8_t, 4>{200, 30, 40, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}) ==
        support::pixelAt(
            support::PixelAtSpec{.canvas = support::Canvas{.width = 32,
                                                           .height = 32,
                                                           .pixels = before},
                                 .x = 0,
                                 .y = 0}));
}

TEST_CASE("a pixel far outside a solid rect is left as it was")
{
  auto canvas = support::makeCanvas(32, 32);
  const auto before = canvas.pixels;
  auto list = render::DisplayList{};
  support::addRect(
      list,
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 20, .height = 20},
                         opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                         support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(canvas.pixels[(std::size_t{31} * 32 + 31) * 4] ==
        before[(std::size_t{31} * 32 + 31) * 4]);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 31, .y = 31}) ==
        support::pixelAt(
            support::PixelAtSpec{.canvas = support::Canvas{.width = 32,
                                                           .height = 32,
                                                           .pixels = before},
                                 .x = 31,
                                 .y = 31}));
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 2, .y = 16}) ==
        support::pixelAt(
            support::PixelAtSpec{.canvas = support::Canvas{.width = 32,
                                                           .height = 32,
                                                           .pixels = before},
                                 .x = 2,
                                 .y = 16}));
}

TEST_CASE("an edge through a pixel centre covers about half of that pixel")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 10.5F,
                                                        .y = 0,
                                                        .width = 10,
                                                        .height = 32},
                                            opaque(OpaqueSpec{.red = 255,
                                                              .green = 255,
                                                              .blue = 255}),
                                            support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  const auto edge = support::pixelAt(
      support::PixelAtSpec{.canvas = canvas, .x = 10, .y = 16});
  CHECK(edge[3] >= 127);
  CHECK(edge[3] <= 129);
  CHECK(edge[0] == edge[3]);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 11, .y = 16}) ==
        std::array<std::uint8_t, 4>{255, 255, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 9, .y = 16}) ==
        std::array<std::uint8_t, 4>{0, 0, 0, 0});
}

TEST_CASE("a symmetric rounded rect renders the same pixels mirrored")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 6, .y = 6, .width = 20, .height = 20},
                         support::color(10, 200, 90, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 5,
                                   .topRight = 5,
                                   .bottomRight = 5,
                                   .bottomLeft = 5};
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  for (auto y = std::uint32_t{0}; y < 32; ++y) {
    for (auto x = std::uint32_t{0}; x < 32; ++x) {
      CHECK(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = y}) ==
            support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = 31 - x, .y = y}));
      CHECK(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = y}) ==
            support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = 31 - y}));
    }
  }
}

TEST_CASE(
    "a clip covering the whole buffer gives the same pixels as a larger clip")
{
  auto whole = blankCanvas(32, 32);
  auto unbounded = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 3, .y = 2, .width = 21, .height = 19},
                         support::color(90, 120, 200, 180),
                         support::wholeCanvas(32, 32));
  rect.shape.radii = render::Radii{.topLeft = 6,
                                   .topRight = 0,
                                   .bottomRight = 4,
                                   .bottomLeft = 9};
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, whole).has_value());
  rect.clip = support::everything();
  auto other = render::DisplayList{};
  support::addRect(other, rect);
  REQUIRE(support::paintWhole(other, unbounded).has_value());
  CHECK(whole.pixels == unbounded.pixels);
}

TEST_CASE("each corner of a rect uses its own radius")
{
  struct Corner
  {
    float radiusTopLeft;
    float radiusTopRight;
    float radiusBottomRight;
    float radiusBottomLeft;
    std::uint32_t cutX;
    std::uint32_t cutY;
  };
  const auto corners = std::array<Corner, 4>{
      Corner{.radiusTopLeft = 8,
             .radiusTopRight = 0,
             .radiusBottomRight = 0,
             .radiusBottomLeft = 0,
             .cutX = 8,
             .cutY = 8},
      Corner{.radiusTopLeft = 0,
             .radiusTopRight = 8,
             .radiusBottomRight = 0,
             .radiusBottomLeft = 0,
             .cutX = 23,
             .cutY = 8},
      Corner{.radiusTopLeft = 0,
             .radiusTopRight = 0,
             .radiusBottomRight = 8,
             .radiusBottomLeft = 0,
             .cutX = 23,
             .cutY = 23},
      Corner{.radiusTopLeft = 0,
             .radiusTopRight = 0,
             .radiusBottomRight = 0,
             .radiusBottomLeft = 8,
             .cutX = 8,
             .cutY = 23},
  };
  for (const auto& corner : corners) {
    auto canvas = blankCanvas(32, 32);
    auto list = render::DisplayList{};
    auto rect =
        support::solidRect(render::Box{.x = 8,
                                       .y = 8,
                                       .width = 16,
                                       .height = 16},
                           opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                           support::everything());
    rect.shape.radii = render::Radii{.topLeft = corner.radiusTopLeft,
                                     .topRight = corner.radiusTopRight,
                                     .bottomRight = corner.radiusBottomRight,
                                     .bottomLeft = corner.radiusBottomLeft};
    support::addRect(list, rect);
    REQUIRE(support::paintWhole(list, canvas).has_value());
    CHECK(support::pixelAt(support::PixelAtSpec{.canvas = canvas,
                                                .x = corner.cutX,
                                                .y = corner.cutY})[3] == 0);
    const auto opposite =
        std::array<std::pair<std::uint32_t, std::uint32_t>, 3>{
            std::pair<std::uint32_t, std::uint32_t>{23, 8},
            std::pair<std::uint32_t, std::uint32_t>{23, 23},
            std::pair<std::uint32_t, std::uint32_t>{8, 23},
    };
    for (const auto& [x, y] : opposite) {
      if (x == corner.cutX && y == corner.cutY) {
        continue;
      }
      CHECK(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = y})[3] ==
            255);
    }
  }
}

TEST_CASE(
    "a border paints the ring with its colour and the inside with the fill")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 32, .height = 32},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 255}),
                         support::everything());
  rect.borderWidth = 4;
  rect.borderColor = opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0});
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 1, .y = 16}) ==
        std::array<std::uint8_t, 4>{255, 0, 0, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 2, .y = 2}) ==
        std::array<std::uint8_t, 4>{255, 0, 0, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 16}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
}

TEST_CASE("a translucent fill composites over the pixel beneath it")
{
  auto canvas = support::makeCanvas(32, 32);
  for (auto offset = std::size_t{0}; offset < canvas.pixels.size();
       offset += 4) {
    canvas.pixels[offset] = std::byte{0};
    canvas.pixels[offset + 1] = std::byte{0};
    canvas.pixels[offset + 2] = std::byte{0};
    canvas.pixels[offset + 3] = std::byte{255};
  }
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 0,
                                                        .y = 0,
                                                        .width = 32,
                                                        .height = 32},
                                            support::color(255, 255, 255, 128),
                                            support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 5, .y = 5}) ==
        std::array<std::uint8_t, 4>{128, 128, 128, 255});
}

TEST_CASE("a later primitive paints over an earlier one")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  support::addRect(
      list,
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 20, .height = 20},
                         opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                         support::everything()));
  support::addRect(list,
                   support::solidRect(
                       render::Box{.x = 10, .y = 10, .width = 20, .height = 20},
                       opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 255}),
                       support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 5, .y = 5}) ==
        std::array<std::uint8_t, 4>{255, 0, 0, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 15, .y = 15}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 25, .y = 25}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 2, .y = 30}) ==
        std::array<std::uint8_t, 4>{0, 0, 0, 0});
}

TEST_CASE("a mask paints each texel in the instance colour")
{
  auto canvas = blankCanvas(32, 32);
  const auto alpha =
      std::array<std::uint8_t, 16>{0,   128, 255, 0,   255, 255, 255, 255,
                                   255, 255, 255, 255, 255, 255, 255, 255};
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 10,
                             .y = 10,
                             .width = 4,
                             .height = 4,
                             .stride = 4,
                             .alpha = alpha,
                             .color = opaque(
                                 OpaqueSpec{.red = 0, .green = 0, .blue = 255}),
                             .clip = support::everything(),
                         });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 10, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 0, 0});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 11, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 128, 128});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 12, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 9, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 0, 0});
}

TEST_CASE("the clip of a mask removes the texels outside it")
{
  auto canvas = blankCanvas(32, 32);
  const auto alpha =
      std::array<std::uint8_t, 16>{255, 255, 255, 255, 255, 255, 255, 255,
                                   255, 255, 255, 255, 255, 255, 255, 255};
  auto list = render::DisplayList{};
  support::addMask(list,
                   render::MaskRecord{
                       .x = 10,
                       .y = 10,
                       .width = 4,
                       .height = 4,
                       .stride = 4,
                       .alpha = alpha,
                       .color = opaque(
                           OpaqueSpec{.red = 255, .green = 255, .blue = 255}),
                       .clip = clipBox(ClipBoxSpec{.x = 0,
                                                   .y = 0,
                                                   .width = 12.5F,
                                                   .height = 32}),
                   });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 11, .y = 10}) ==
        std::array<std::uint8_t, 4>{255, 255, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 12, .y = 10}) ==
        std::array<std::uint8_t, 4>{128, 128, 128, 128});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 13, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 0, 0});
}

TEST_CASE("a rect is cut by its clip")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  support::addRect(
      list,
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 32, .height = 32},
                         opaque(OpaqueSpec{.red = 9, .green = 9, .blue = 9}),
                         clipBox(ClipBoxSpec{.x = 0,
                                             .y = 0,
                                             .width = 16,
                                             .height = 32})));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 15, .y = 10}) ==
        std::array<std::uint8_t, 4>{9, 9, 9, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 0, 0});
}

TEST_CASE("a linear gradient matches its end stops at the end pixels")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 0, .blue = 0})},
      render::GradientStop{.offset = 1,
                           .color = opaque(OpaqueSpec{.red = 255,
                                                      .green = 255,
                                                      .blue = 255})},
  };
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 32, .height = 32},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                         support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 0, .y = 0},
      .end = render::Point{.x = 32, .y = 0},
      .radius = 0,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 2,
  };
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  for (auto y = std::uint32_t{0}; y < 32; ++y) {
    CHECK(support::pixelAt(
              support::PixelAtSpec{.canvas = canvas, .x = 0, .y = y})[0] <= 9);
    CHECK(support::pixelAt(
              support::PixelAtSpec{.canvas = canvas, .x = 31, .y = y})[0] >=
          246);
    CHECK(support::pixelAt(
              support::PixelAtSpec{.canvas = canvas, .x = 31, .y = y})[3] ==
          255);
  }
}

TEST_CASE("a radial gradient is at its first stop in the centre and its last "
          "stop at the radius")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0})},
      render::GradientStop{.offset = 1,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 0, .blue = 255})},
  };
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 32, .height = 32},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                         support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::radial,
      .start = render::Point{.x = 16, .y = 16},
      .end = render::Point{},
      .radius = 16,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 2,
  };
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  const auto centre = support::pixelAt(
      support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 16});
  CHECK(centre[0] >= 240);
  CHECK(centre[2] <= 15);
  const auto rim = support::pixelAt(
      support::PixelAtSpec{.canvas = canvas, .x = 31, .y = 16});
  CHECK(rim[2] >= 240);
  CHECK(rim[0] <= 15);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0})[2] >= 250);
}

TEST_CASE("a conic gradient picks the stop for each exact angle")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0})},
      render::GradientStop{.offset = 0.25F,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 255, .blue = 0})},
      render::GradientStop{.offset = 0.5F,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 0, .blue = 255})},
      render::GradientStop{.offset = 0.75F,
                           .color = opaque(OpaqueSpec{.red = 255,
                                                      .green = 255,
                                                      .blue = 255})},
      render::GradientStop{.offset = 1,
                           .color = opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0})},
  };
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 32, .height = 32},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                         support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::conic,
      .start = render::Point{.x = 16.5F, .y = 16.5F},
      .end = render::Point{},
      .radius = 0,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 5,
  };
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 20, .y = 16}) ==
        std::array<std::uint8_t, 4>{255, 0, 0, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 20}) ==
        std::array<std::uint8_t, 4>{0, 255, 0, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 12, .y = 16}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 12}) ==
        std::array<std::uint8_t, 4>{255, 255, 255, 255});
}

TEST_CASE("a shadow is strongest at its centre and symmetric about it")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  support::addShadow(
      list, render::ShadowRecord{
                .box = render::Box{.x = 8, .y = 8, .width = 16, .height = 16},
                .radius = 0,
                .offset = render::Point{},
                .blur = 6,
                .spread = 0,
                .color = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                .clip = support::everything(),
            });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 16})[3] >=
        240);
  for (auto y = std::uint32_t{0}; y < 32; ++y) {
    for (auto x = std::uint32_t{0}; x < 32; ++x) {
      CHECK(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = y}) ==
            support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = 31 - x, .y = y}));
      CHECK(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = y}) ==
            support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = x, .y = 31 - y}));
    }
  }
}

TEST_CASE("a shadow far from its box is transparent")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  support::addShadow(
      list, render::ShadowRecord{
                .box = render::Box{.x = 8, .y = 8, .width = 16, .height = 16},
                .radius = 0,
                .offset = render::Point{},
                .blur = 6,
                .spread = 0,
                .color = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                .clip = support::everything(),
            });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0})[3] <= 1);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 31, .y = 31})[3] <= 1);
}

TEST_CASE("a shadow moves with its offset")
{
  auto plain = blankCanvas(32, 32);
  auto moved = blankCanvas(32, 32);
  const auto shadow = render::ShadowRecord{
      .box = render::Box{.x = 8, .y = 8, .width = 16, .height = 16},
      .radius = 0,
      .offset = render::Point{},
      .blur = 6,
      .spread = 0,
      .color = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
      .clip = support::everything(),
  };
  auto plainList = render::DisplayList{};
  support::addShadow(plainList, shadow);
  auto movedList = render::DisplayList{};
  auto offsetShadow = shadow;
  offsetShadow.offset = render::Point{.x = 6, .y = 0};
  support::addShadow(movedList, offsetShadow);
  REQUIRE(support::paintWhole(plainList, plain).has_value());
  REQUIRE(support::paintWhole(movedList, moved).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = plain, .x = 12, .y = 16})[3] -
            support::pixelAt(
                support::PixelAtSpec{.canvas = moved, .x = 12, .y = 16})[3] >
        100);
}

TEST_CASE("a spread enlarges a shadow")
{
  auto tight = blankCanvas(32, 32);
  auto wide = blankCanvas(32, 32);
  auto plainList = render::DisplayList{};
  support::addShadow(
      plainList,
      render::ShadowRecord{
          .box = render::Box{.x = 8, .y = 8, .width = 16, .height = 16},
          .radius = 0,
          .offset = render::Point{},
          .blur = 2,
          .spread = 0,
          .color = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
          .clip = support::everything(),
      });
  auto spreadList = render::DisplayList{};
  support::addShadow(
      spreadList,
      render::ShadowRecord{
          .box = render::Box{.x = 8, .y = 8, .width = 16, .height = 16},
          .radius = 0,
          .offset = render::Point{},
          .blur = 2,
          .spread = 4,
          .color = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
          .clip = support::everything(),
      });
  REQUIRE(support::paintWhole(plainList, tight).has_value());
  REQUIRE(support::paintWhole(spreadList, wide).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = wide, .x = 5, .y = 16})[3] >
        support::pixelAt(
            support::PixelAtSpec{.canvas = tight, .x = 5, .y = 16})[3]);
}

TEST_CASE("a shadow with zero blur has a hard edge")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  support::addShadow(
      list, render::ShadowRecord{
                .box = render::Box{.x = 8, .y = 8, .width = 16, .height = 16},
                .radius = 0,
                .offset = render::Point{},
                .blur = 0,
                .spread = 0,
                .color = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                .clip = support::everything(),
            });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 16, .y = 16})[3] >=
        250);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 5, .y = 16})[3] <= 1);
}

TEST_CASE(
    "a border that is wider than the rect fills it with the border colour")
{
  auto canvas = blankCanvas(8, 8);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 8, .height = 8},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 255}),
                         support::everything());
  rect.borderWidth = 9;
  rect.borderColor = opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0});
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 3, .y = 3}) ==
        std::array<std::uint8_t, 4>{255, 0, 0, 255});
}

TEST_CASE("a radius far larger than the box paints the same pill as the fitted "
          "radius")
{
  auto pill = blankCanvas(48, 24);
  auto fitted = blankCanvas(48, 24);
  auto pillList = render::DisplayList{};
  auto fittedList = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 2, .width = 40, .height = 20},
                         opaque(
                             OpaqueSpec{.red = 10, .green = 200, .blue = 30}),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 1e6F,
                                   .topRight = 1e6F,
                                   .bottomRight = 1e6F,
                                   .bottomLeft = 1e6F};
  support::addRect(pillList, rect);
  rect.shape.radii = render::Radii{.topLeft = 10,
                                   .topRight = 10,
                                   .bottomRight = 10,
                                   .bottomLeft = 10};
  support::addRect(fittedList, rect);
  REQUIRE(support::paintWhole(pillList, pill).has_value());
  REQUIRE(support::paintWhole(fittedList, fitted).has_value());
  CHECK(pill.pixels == fitted.pixels);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = pill, .x = 4, .y = 2})[3] == 0);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = pill, .x = 24, .y = 12})[3] == 255);
}

TEST_CASE("overlapping corner radii on one side are scaled to fit that side")
{
  auto scaled = blankCanvas(100, 100);
  auto fitted = blankCanvas(100, 100);
  auto scaledList = render::DisplayList{};
  auto fittedList = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0,
                                     .y = 0,
                                     .width = 100,
                                     .height = 100},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 255}),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 90,
                                   .topRight = 30,
                                   .bottomRight = 0,
                                   .bottomLeft = 0};
  support::addRect(scaledList, rect);
  rect.shape.radii = render::Radii{.topLeft = 75,
                                   .topRight = 25,
                                   .bottomRight = 0,
                                   .bottomLeft = 0};
  support::addRect(fittedList, rect);
  REQUIRE(support::paintWhole(scaledList, scaled).has_value());
  REQUIRE(support::paintWhole(fittedList, fitted).has_value());
  CHECK(scaled.pixels == fitted.pixels);
}

TEST_CASE(
    "a clip whose overlapping radii are scaled clips like the fitted radii")
{
  auto scaled = blankCanvas(40, 40);
  auto fitted = blankCanvas(40, 40);
  auto scaledList = render::DisplayList{};
  auto fittedList = render::DisplayList{};
  const auto box = render::Box{.x = 0, .y = 0, .width = 40, .height = 40};
  auto rect =
      support::solidRect(box,
                         opaque(
                             OpaqueSpec{.red = 255, .green = 128, .blue = 0}),
                         support::everything());
  rect.clip = render::RoundedRect{
      .box = box,
      .radii = render::Radii{.topLeft = 60,
                             .topRight = 60,
                             .bottomRight = 0,
                             .bottomLeft = 0},
  };
  support::addRect(scaledList, rect);
  rect.clip.radii = render::Radii{.topLeft = 20,
                                  .topRight = 20,
                                  .bottomRight = 0,
                                  .bottomLeft = 0};
  support::addRect(fittedList, rect);
  REQUIRE(support::paintWhole(scaledList, scaled).has_value());
  REQUIRE(support::paintWhole(fittedList, fitted).has_value());
  CHECK(scaled.pixels == fitted.pixels);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = scaled, .x = 0, .y = 0})[3] == 0);
}

TEST_CASE("corner radii that exactly fill a side are kept unchanged")
{
  auto canvas = blankCanvas(100, 100);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0,
                                     .y = 0,
                                     .width = 100,
                                     .height = 100},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 255}),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 50,
                                   .topRight = 50,
                                   .bottomRight = 50,
                                   .bottomLeft = 50};
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 50, .y = 50})[3] ==
        255);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 1, .y = 1})[3] == 0);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 50, .y = 0})[3] >= 240);
}

TEST_CASE("a corner radius longer than half the side does not paint past its "
          "arc at the centre line")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 9, .height = 9},
                         opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 9,
                                   .topRight = 0,
                                   .bottomRight = 0,
                                   .bottomLeft = 0};
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 4, .y = 0})[3] == 0);
}

TEST_CASE("a rect with zero width paints nothing even on a pixel centre")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  support::addRect(list,
                   support::solidRect(
                       render::Box{.x = 4.5F, .y = 0, .width = 0, .height = 16},
                       opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                       support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 4, .y = 8})[3] == 0);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 5, .y = 8})[3] == 0);
}

TEST_CASE("a left side whose radii overlap the height is fitted to that height")
{
  const auto paintWithLeftRadius = [](float radius) {
    auto canvas = blankCanvas(32, 32);
    auto list = render::DisplayList{};
    auto rect =
        support::solidRect(render::Box{.x = 4,
                                       .y = 4,
                                       .width = 20,
                                       .height = 10},
                           opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                           support::everything());
    rect.shape.radii = render::Radii{.topLeft = radius,
                                     .topRight = 0,
                                     .bottomRight = 0,
                                     .bottomLeft = radius};
    support::addRect(list, rect);
    REQUIRE(support::paintWhole(list, canvas).has_value());
    return canvas;
  };
  CHECK(paintWithLeftRadius(8).pixels == paintWithLeftRadius(5).pixels);
}

TEST_CASE("a hard stop at the start keeps the first colour at the start edge")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0})},
      render::GradientStop{.offset = 0,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 0, .blue = 255})},
  };
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 16, .height = 16},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                         support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 0.5F, .y = 0.5F},
      .end = render::Point{.x = 8.5F, .y = 0.5F},
      .radius = 0,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 2,
  };
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0}) ==
        std::array<std::uint8_t, 4>{255, 0, 0, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 1, .y = 0}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
}

TEST_CASE("a hard middle stop shows the stop after it exactly at its offset")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0})},
      render::GradientStop{.offset = 0.5F,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 0, .blue = 255})},
      render::GradientStop{.offset = 0.5F,
                           .color = opaque(
                               OpaqueSpec{.red = 0, .green = 255, .blue = 0})},
      render::GradientStop{.offset = 1,
                           .color = opaque(OpaqueSpec{.red = 255,
                                                      .green = 255,
                                                      .blue = 255})},
  };
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 16, .height = 16},
                         opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 0}),
                         support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 0.5F, .y = 0.5F},
      .end = render::Point{.x = 8.5F, .y = 0.5F},
      .radius = 0,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 4,
  };
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 4, .y = 0}) ==
        std::array<std::uint8_t, 4>{0, 255, 0, 255});
}

TEST_CASE("a clip edge through a border ring covers that ring pixel by half")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 16, .height = 16},
                         support::color(0, 0, 0, 0),
                         clipBox(ClipBoxSpec{.x = 0,
                                             .y = 0,
                                             .width = 18.5F,
                                             .height = 32}));
  rect.borderWidth = 2.0F;
  rect.borderColor = opaque(OpaqueSpec{.red = 0, .green = 0, .blue = 255});
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 5, .y = 10}) ==
        std::array<std::uint8_t, 4>{0, 0, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 18, .y = 10})[3] >=
        126);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 18, .y = 10})[3] <=
        130);
}

TEST_CASE("a clip edge through a pixel centre covers that pixel by half")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  support::addRect(
      list,
      support::solidRect(
          render::Box{.x = 0, .y = 0, .width = 16, .height = 16},
          opaque(OpaqueSpec{.red = 255, .green = 255, .blue = 255}),
          clipBox(ClipBoxSpec{.x = 0, .y = 0, .width = 4.5F, .height = 16})));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 4, .y = 8})[3] >= 126);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 4, .y = 8})[3] <= 130);
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 3, .y = 8})[3] == 255);
}

TEST_CASE("a mask reads each row from its stride rather than its width")
{
  auto canvas = blankCanvas(32, 32);
  const auto alpha = std::array<std::uint8_t, 12>{255, 255, 255, 255, 9, 9,
                                                  255, 255, 255, 255, 0, 0};
  auto list = render::DisplayList{};
  support::addMask(list,
                   render::MaskRecord{
                       .x = 10,
                       .y = 10,
                       .width = 4,
                       .height = 2,
                       .stride = 6,
                       .alpha = alpha,
                       .color = opaque(
                           OpaqueSpec{.red = 255, .green = 255, .blue = 255}),
                       .clip = support::everything(),
                   });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 10, .y = 11}) ==
        std::array<std::uint8_t, 4>{255, 255, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 13, .y = 11}) ==
        std::array<std::uint8_t, 4>{255, 255, 255, 255});
  CHECK(support::pixelAt(
            support::PixelAtSpec{.canvas = canvas, .x = 14, .y = 10})[3] == 0);
}

TEST_CASE("a shadow wider than one strip paints every column of its body")
{
  auto canvas = blankCanvas(256, 16);
  auto list = render::DisplayList{};
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 28,
                                                  .y = 4,
                                                  .width = 200,
                                                  .height = 8},
                               .radius = 0,
                               .offset = render::Point{},
                               .blur = 2,
                               .spread = 0,
                               .color = support::color(0, 0, 0, 128),
                               .clip = support::everything(),
                           });
  REQUIRE(support::paintWhole(list, canvas).has_value());
  const auto body = support::pixelAt(
      support::PixelAtSpec{.canvas = canvas, .x = 40, .y = 8})[3];
  REQUIRE(body > 0);
  for (auto x = std::uint32_t{40}; x < 200; ++x) {
    CHECK(support::pixelAt(
              support::PixelAtSpec{.canvas = canvas, .x = x, .y = 8})[3] ==
          body);
  }
}

TEST_CASE(
    "a corner radius longer than half the side follows its arc at every pixel")
{
  struct Case
  {
    render::Radii radii;
    double centreX = 0.0;
    double centreY = 0.0;
  };
  const auto cases = std::array<Case, 4>{
      Case{.radii = render::Radii{.topLeft = 9,
                                  .topRight = 0,
                                  .bottomRight = 0,
                                  .bottomLeft = 0},
           .centreX = 9,
           .centreY = 9},
      Case{.radii = render::Radii{.topLeft = 0,
                                  .topRight = 9,
                                  .bottomRight = 0,
                                  .bottomLeft = 0},
           .centreX = 0,
           .centreY = 9},
      Case{.radii = render::Radii{.topLeft = 0,
                                  .topRight = 0,
                                  .bottomRight = 9,
                                  .bottomLeft = 0},
           .centreX = 0,
           .centreY = 0},
      Case{.radii = render::Radii{.topLeft = 0,
                                  .topRight = 0,
                                  .bottomRight = 0,
                                  .bottomLeft = 9},
           .centreX = 9,
           .centreY = 0},
  };
  for (const auto& corner : cases) {
    auto canvas = blankCanvas(16, 16);
    auto list = render::DisplayList{};
    auto rect =
        support::solidRect(render::Box{.x = 0, .y = 0, .width = 9, .height = 9},
                           opaque(
                               OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                           support::everything());
    rect.shape.radii = corner.radii;
    support::addRect(list, rect);
    REQUIRE(support::paintWhole(list, canvas).has_value());
    for (auto y = std::uint32_t{0}; y < 9; ++y) {
      for (auto x = std::uint32_t{0}; x < 9; ++x) {
        const auto expected =
            255.0 *
            arcCoverage(
                ArcCoverageSpec{.centreX = corner.centreX,
                                .centreY = corner.centreY,
                                .radius = 9.0,
                                .pixelX = static_cast<double>(x) + 0.5,
                                .pixelY = static_cast<double>(y) + 0.5});
        CHECK(std::fabs(static_cast<double>(support::pixelAt(
                            support::PixelAtSpec{.canvas = canvas,
                                                 .x = x,
                                                 .y = y})[3]) -
                        expected) <= 1.5);
      }
    }
  }
}

TEST_CASE("two opposite corner radii longer than half the side form a lens")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 9, .height = 9},
                         opaque(OpaqueSpec{.red = 255, .green = 0, .blue = 0}),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 9,
                                   .topRight = 0,
                                   .bottomRight = 9,
                                   .bottomLeft = 0};
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  for (auto y = std::uint32_t{0}; y < 9; ++y) {
    for (auto x = std::uint32_t{0}; x < 9; ++x) {
      const auto px = static_cast<double>(x) + 0.5;
      const auto py = static_cast<double>(y) + 0.5;
      const auto expected =
          255.0 * std::min(arcCoverage(ArcCoverageSpec{.centreX = 9.0,
                                                       .centreY = 9.0,
                                                       .radius = 9.0,
                                                       .pixelX = px,
                                                       .pixelY = py}),
                           arcCoverage(ArcCoverageSpec{.centreX = 0.0,
                                                       .centreY = 0.0,
                                                       .radius = 9.0,
                                                       .pixelX = px,
                                                       .pixelY = py}));
      CHECK(
          std::fabs(
              static_cast<double>(support::pixelAt(
                  support::PixelAtSpec{.canvas = canvas, .x = x, .y = y})[3]) -
              expected) <= 1.5);
    }
  }
}

TEST_CASE("ordinary rounded corners keep their pixels unchanged")
{
  auto canvas = blankCanvas(32, 32);
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 20, .height = 12},
                         opaque(
                             OpaqueSpec{.red = 200, .green = 30, .blue = 40}),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 6,
                                   .topRight = 3,
                                   .bottomRight = 0,
                                   .bottomLeft = 5};
  support::addRect(list, rect);
  REQUIRE(support::paintWhole(list, canvas).has_value());
  auto hash = FNV_OFFSET_BASIS;
  for (const auto byte : canvas.pixels) {
    hash ^= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(byte));
    hash *= FNV_PRIME;
  }
  CHECK(hash == ORDINARY_CORNERS_HASH);
}

TEST_CASE("a box corner between pixel centres is antialiased by the Euclidean "
          "distance to it")
{
  auto canvas = blankCanvas(16, 16);
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 0.75F,
                                                        .y = 0.75F,
                                                        .width = 8,
                                                        .height = 8},
                                            opaque(OpaqueSpec{.red = 255,
                                                              .green = 0,
                                                              .blue = 0}),
                                            support::everything()));
  REQUIRE(support::paintWhole(list, canvas).has_value());
  const auto expected =
      255.0 * std::clamp(0.5 - std::hypot(0.25, 0.25), 0.0, 1.0);
  CHECK(std::fabs(
            static_cast<double>(support::pixelAt(
                support::PixelAtSpec{.canvas = canvas, .x = 0, .y = 0})[3]) -
            expected) <= 1.5);
}
