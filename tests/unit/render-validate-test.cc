#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"
#include "render/render-errors.hxx"

#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>

namespace
{
namespace errors = nacar::render_errors;
namespace render = nacar::render;
namespace support = nacar::render_test;

constexpr float NAN_VALUE = std::numeric_limits<float>::quiet_NaN();
constexpr float INFINITE_VALUE = std::numeric_limits<float>::infinity();

render::RectRecord validRect()
{
  return support::solidRect(render::Box{.x = 1,
                                        .y = 1,
                                        .width = 4,
                                        .height = 4},
                            support::color(200, 10, 10, 255),
                            support::everything());
}

render::Gradient linearGradient(std::uint32_t firstStop, std::uint32_t count)
{
  return render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 0, .y = 0},
      .end = render::Point{.x = 8, .y = 0},
      .radius = 0,
      .startTurn = 0,
      .firstStop = firstStop,
      .stopCount = count,
  };
}

std::array<render::GradientStop, 2> twoStops()
{
  return std::array<render::GradientStop, 2>{
      render::GradientStop{.offset = 0, .color = support::color(0, 0, 0, 255)},
      render::GradientStop{.offset = 1,
                           .color = support::color(255, 255, 255, 255)},
  };
}

render::RectRecord gradientRect(render::Gradient gradient)
{
  auto rect = validRect();
  rect.fill.gradient = gradient;
  return rect;
}

nacar::Result<void> paintList(const render::DisplayList& list)
{
  auto canvas = support::makeCanvas(8, 8);
  return support::paintWhole(list, canvas);
}

void expectError(const nacar::Result<void>& result,
                 const nacar::ErrorDefinition& definition)
{
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), definition));
}

nacar::Result<void> paintGradient(render::Gradient gradient)
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(gradient));
  return paintList(list);
}
}

TEST_CASE("a valid display list paints without error")
{
  auto list = render::DisplayList{};
  support::addRect(list, validRect());
  CHECK(paintList(list).has_value());
}

TEST_CASE("a target whose stride cannot hold one row is rejected")
{
  auto pixels = std::array<std::byte, 128>{};
  const auto target =
      render::Target{.width = 8, .height = 8, .stride = 16, .pixels = pixels};
  const auto list = render::DisplayList{};
  const auto damage = std::array<render::PixelRect, 1>{
      render::PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}};
  expectError(render::paint(render::PaintRequest{.list = list,
                                                 .target = target,
                                                 .damage = damage}),
              errors::INVALID_TARGET);
}

TEST_CASE("a target whose buffer cannot hold every row is rejected")
{
  auto pixels = std::array<std::byte, 100>{};
  const auto target =
      render::Target{.width = 8, .height = 8, .stride = 32, .pixels = pixels};
  const auto list = render::DisplayList{};
  const auto damage = std::array<render::PixelRect, 1>{
      render::PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}};
  expectError(render::paint(render::PaintRequest{.list = list,
                                                 .target = target,
                                                 .damage = damage}),
              errors::INVALID_TARGET);
}

TEST_CASE("a target with a zero height accepts any buffer")
{
  auto pixels = std::array<std::byte, 0>{};
  const auto target =
      render::Target{.width = 0, .height = 0, .stride = 0, .pixels = pixels};
  const auto list = render::DisplayList{};
  const auto damage = std::array<render::PixelRect, 1>{
      render::PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}};
  CHECK(render::paint(render::PaintRequest{.list = list,
                                           .target = target,
                                           .damage = damage})
            .has_value());
}

TEST_CASE("a damage rectangle with a negative width is rejected")
{
  auto canvas = support::makeCanvas(8, 8);
  const auto list = render::DisplayList{};
  const auto damage = std::array<render::PixelRect, 1>{
      render::PixelRect{.x = 0, .y = 0, .width = -1, .height = 8}};
  expectError(render::paint(
                  render::PaintRequest{.list = list,
                                       .target = support::targetOf(canvas),
                                       .damage = damage}),
              errors::NEGATIVE_SIZE);
}

TEST_CASE("a damage rectangle with a negative height is rejected")
{
  auto canvas = support::makeCanvas(8, 8);
  const auto list = render::DisplayList{};
  const auto damage = std::array<render::PixelRect, 1>{
      render::PixelRect{.x = 0, .y = 0, .width = 8, .height = -3}};
  expectError(render::paint(
                  render::PaintRequest{.list = list,
                                       .target = support::targetOf(canvas),
                                       .damage = damage}),
              errors::NEGATIVE_SIZE);
}

TEST_CASE("an order entry that names a missing rect is rejected")
{
  auto list = render::DisplayList{};
  list.order.push_back(
      render::PrimitiveRef{.kind = render::PrimitiveKind::rect, .index = 0});
  expectError(paintList(list), errors::INVALID_REFERENCE);
}

TEST_CASE("an order entry that names a missing shadow is rejected")
{
  auto list = render::DisplayList{};
  list.order.push_back(
      render::PrimitiveRef{.kind = render::PrimitiveKind::shadow, .index = 0});
  expectError(paintList(list), errors::INVALID_REFERENCE);
}

TEST_CASE("an order entry that names a missing mask is rejected")
{
  auto list = render::DisplayList{};
  list.order.push_back(
      render::PrimitiveRef{.kind = render::PrimitiveKind::mask, .index = 0});
  expectError(paintList(list), errors::INVALID_REFERENCE);
}

TEST_CASE("a gradient whose stops lie beyond the stop list is rejected")
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(1, 2)));
  expectError(paintList(list), errors::INVALID_REFERENCE);
}

TEST_CASE("a rect with a NaN coordinate is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.box.x = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with an infinite radius is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.topLeft = INFINITE_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with a negative width is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.box.width = -1;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_SIZE);
}

TEST_CASE("a rect with a negative radius is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.bottomLeft = -0.5F;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_RADIUS);
}

TEST_CASE(
    "a rect radius larger than half the shorter side is scaled, not rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.topRight = 2.5F;
  support::addRect(list, rect);
  CHECK(paintList(list).has_value());
}

TEST_CASE("a rect radius of exactly half the shorter side is accepted")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii = render::Radii{.topLeft = 2,
                                   .topRight = 2,
                                   .bottomRight = 2,
                                   .bottomLeft = 2};
  support::addRect(list, rect);
  CHECK(paintList(list).has_value());
}

TEST_CASE("a rect with a NaN border width is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.borderWidth = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with a negative border width is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.borderWidth = -1;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_BORDER);
}

TEST_CASE("a clip with a NaN coordinate is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.clip.box.y = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a clip with a negative radius is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.clip.radii.topLeft = -1;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_RADIUS);
}

TEST_CASE("a clip with a negative size is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.clip.box.height = -2;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_SIZE);
}

TEST_CASE(
    "a clip radius larger than half the shorter side is scaled, not rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.clip.box = render::Box{.x = 0, .y = 0, .width = 4, .height = 4};
  rect.clip.radii.bottomRight = 9;
  support::addRect(list, rect);
  CHECK(paintList(list).has_value());
}

TEST_CASE("a gradient with a single stop is rejected")
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 1)));
  expectError(paintList(list), errors::TOO_FEW_STOPS);
}

TEST_CASE("a gradient with no stops is rejected")
{
  auto list = render::DisplayList{};
  support::addRect(list, gradientRect(linearGradient(0, 0)));
  expectError(paintList(list), errors::TOO_FEW_STOPS);
}

TEST_CASE("a gradient stop offset above one is rejected")
{
  auto list = render::DisplayList{};
  auto stops = twoStops();
  stops[1].offset = 1.5F;
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 2)));
  expectError(paintList(list), errors::STOP_OUT_OF_RANGE);
}

TEST_CASE("a gradient stop offset below zero is rejected")
{
  auto list = render::DisplayList{};
  auto stops = twoStops();
  stops[0].offset = -0.25F;
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 2)));
  expectError(paintList(list), errors::STOP_OUT_OF_RANGE);
}

TEST_CASE("a gradient stop with a NaN offset is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto stops = twoStops();
  stops[1].offset = NAN_VALUE;
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 2)));
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("gradient stops whose offsets decrease are rejected")
{
  auto list = render::DisplayList{};
  auto stops = std::array<render::GradientStop, 3>{
      render::GradientStop{.offset = 0, .color = support::color(0, 0, 0, 255)},
      render::GradientStop{.offset = 0.75F,
                           .color = support::color(9, 9, 9, 255)},
      render::GradientStop{.offset = 0.5F,
                           .color = support::color(255, 255, 255, 255)},
  };
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 3)));
  expectError(paintList(list), errors::UNSORTED_STOPS);
}

TEST_CASE("a second gradient stop whose offset is below the first is rejected")
{
  auto list = render::DisplayList{};
  auto stops = std::array<render::GradientStop, 2>{
      render::GradientStop{.offset = 0.8F,
                           .color = support::color(0, 0, 0, 255)},
      render::GradientStop{.offset = 0.2F,
                           .color = support::color(255, 255, 255, 255)},
  };
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 2)));
  expectError(paintList(list), errors::UNSORTED_STOPS);
}

TEST_CASE("gradient stops with equal offsets are accepted as a hard stop")
{
  auto list = render::DisplayList{};
  auto stops = std::array<render::GradientStop, 3>{
      render::GradientStop{.offset = 0, .color = support::color(0, 0, 0, 255)},
      render::GradientStop{.offset = 0.5F,
                           .color = support::color(9, 9, 9, 255)},
      render::GradientStop{.offset = 0.5F,
                           .color = support::color(255, 255, 255, 255)},
  };
  list.stops.assign(stops.begin(), stops.end());
  support::addRect(list, gradientRect(linearGradient(0, 3)));
  CHECK(paintList(list).has_value());
}

TEST_CASE("a linear gradient with equal end points is rejected")
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  auto gradient = linearGradient(0, 2);
  gradient.end = gradient.start;
  support::addRect(list, gradientRect(gradient));
  expectError(paintList(list), errors::INVALID_GRADIENT);
}

TEST_CASE("a radial gradient with zero radius is rejected")
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  auto gradient = linearGradient(0, 2);
  gradient.kind = render::GradientKind::radial;
  gradient.radius = 0;
  support::addRect(list, gradientRect(gradient));
  expectError(paintList(list), errors::INVALID_GRADIENT);
}

TEST_CASE("a gradient with an infinite start point is rejected as non-finite")
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  auto gradient = linearGradient(0, 2);
  gradient.start.x = INFINITE_VALUE;
  support::addRect(list, gradientRect(gradient));
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a conic gradient with an infinite start turn is rejected")
{
  auto list = render::DisplayList{};
  const auto stops = twoStops();
  list.stops.assign(stops.begin(), stops.end());
  auto gradient = linearGradient(0, 2);
  gradient.kind = render::GradientKind::conic;
  gradient.startTurn = INFINITE_VALUE;
  support::addRect(list, gradientRect(gradient));
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a shadow with a negative blur is rejected")
{
  auto list = render::DisplayList{};
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 2,
                                                  .y = 2,
                                                  .width = 4,
                                                  .height = 4},
                               .radius = 0,
                               .offset = render::Point{},
                               .blur = -2,
                               .spread = 0,
                               .color = support::color(0, 0, 0, 128),
                               .clip = support::everything(),
                           });
  expectError(paintList(list), errors::NEGATIVE_BLUR);
}

TEST_CASE(
    "a shadow with a NaN blur, offset or spread is rejected as non-finite")
{
  struct MakeShadowSpec
  {
    float blur = 0.0F;
    render::Point offset{};
    float spread = 0.0F;
  };
  const auto make = [](MakeShadowSpec spec) {
    const auto [blur, offset, spread] = spec;
    auto list = render::DisplayList{};
    support::addShadow(list, render::ShadowRecord{
                                 .box = render::Box{.x = 2,
                                                    .y = 2,
                                                    .width = 4,
                                                    .height = 4},
                                 .radius = 0,
                                 .offset = offset,
                                 .blur = blur,
                                 .spread = spread,
                                 .color = support::color(0, 0, 0, 128),
                                 .clip = support::everything(),
                             });
    return list;
  };
  expectError(paintList(make(MakeShadowSpec{.blur = NAN_VALUE,
                                            .offset = render::Point{},
                                            .spread = 0})),
              errors::NON_FINITE);
  expectError(paintList(
                  make(MakeShadowSpec{.blur = 1,
                                      .offset =
                                          render::Point{.x = NAN_VALUE, .y = 0},
                                      .spread = 0})),
              errors::NON_FINITE);
  expectError(paintList(make(MakeShadowSpec{.blur = 1,
                                            .offset = render::Point{},
                                            .spread = NAN_VALUE})),
              errors::NON_FINITE);
}

TEST_CASE("a shadow with a negative size is rejected")
{
  auto list = render::DisplayList{};
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 2,
                                                  .y = 2,
                                                  .width = -4,
                                                  .height = 4},
                               .radius = 0,
                               .offset = render::Point{},
                               .blur = 2,
                               .spread = 0,
                               .color = support::color(0, 0, 0, 128),
                               .clip = support::everything(),
                           });
  expectError(paintList(list), errors::NEGATIVE_SIZE);
}

TEST_CASE("a shadow whose clip has a negative size is rejected")
{
  auto list = render::DisplayList{};
  support::addShadow(
      list,
      render::ShadowRecord{
          .box = render::Box{.x = 2, .y = 2, .width = 4, .height = 4},
          .radius = 0,
          .offset = render::Point{},
          .blur = 2,
          .spread = 0,
          .color = support::color(0, 0, 0, 128),
          .clip =
              render::RoundedRect{
                  .box = render::Box{.x = 0, .y = 0, .width = -4, .height = 4},
                  .radii = render::Radii{},
              },
      });
  expectError(paintList(list), errors::NEGATIVE_SIZE);
}

TEST_CASE(
    "a shadow radius larger than half the shorter side is scaled, not rejected")
{
  auto list = render::DisplayList{};
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 2,
                                                  .y = 2,
                                                  .width = 4,
                                                  .height = 4},
                               .radius = 3,
                               .offset = render::Point{},
                               .blur = 2,
                               .spread = 0,
                               .color = support::color(0, 0, 0, 128),
                               .clip = support::everything(),
                           });
  CHECK(paintList(list).has_value());
}

TEST_CASE("a mask whose stride is smaller than its width is rejected")
{
  auto alpha = std::array<std::uint8_t, 64>{};
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 8,
                             .height = 8,
                             .stride = 4,
                             .alpha = alpha,
                             .color = support::color(0, 0, 0, 255),
                             .clip = support::everything(),
                         });
  expectError(paintList(list), errors::INVALID_MASK);
}

TEST_CASE("a mask whose clip has a negative size is rejected")
{
  auto alpha = std::array<std::uint8_t, 64>{};
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 8,
                             .height = 8,
                             .stride = 8,
                             .alpha = alpha,
                             .color = support::color(0, 0, 0, 255),
                             .clip =
                                 render::RoundedRect{
                                     .box = render::Box{.x = 0,
                                                        .y = 0,
                                                        .width = -4,
                                                        .height = 8},
                                     .radii = render::Radii{},
                                 },
                         });
  expectError(paintList(list), errors::NEGATIVE_SIZE);
}

TEST_CASE("a mask whose alpha span cannot hold every row is rejected")
{
  auto alpha = std::array<std::uint8_t, 40>{};
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 8,
                             .height = 8,
                             .stride = 8,
                             .alpha = alpha,
                             .color = support::color(0, 0, 0, 255),
                             .clip = support::everything(),
                         });
  expectError(paintList(list), errors::INVALID_MASK);
}

TEST_CASE("a mask whose alpha span ends exactly at its last row is accepted")
{
  auto alpha = std::array<std::uint8_t, 28>{};
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 4,
                             .height = 4,
                             .stride = 8,
                             .alpha = alpha,
                             .color = support::color(0, 0, 0, 255),
                             .clip = support::everything(),
                         });
  CHECK(paintList(list).has_value());
}

TEST_CASE("a mask whose alpha span is one byte short of its last row is "
          "rejected")
{
  auto alpha = std::array<std::uint8_t, 27>{};
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 4,
                             .height = 4,
                             .stride = 8,
                             .alpha = alpha,
                             .color = support::color(0, 0, 0, 255),
                             .clip = support::everything(),
                         });
  expectError(paintList(list), errors::INVALID_MASK);
}

TEST_CASE("a rejected display list leaves the target untouched")
{
  auto canvas = support::makeCanvas(8, 8);
  const auto before = canvas.pixels;
  auto list = render::DisplayList{};
  support::addRect(list, validRect());
  auto invalid = validRect();
  invalid.shape.box.width = -1;
  support::addRect(list, invalid);
  expectError(support::paintWhole(list, canvas), errors::NEGATIVE_SIZE);
  CHECK(canvas.pixels == before);
}

TEST_CASE("a rect with a NaN width is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.box.width = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with an infinite height is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.box.height = INFINITE_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with a NaN top-right radius is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.topRight = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with a NaN bottom-right radius is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.bottomRight = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a rect with a NaN bottom-left radius is rejected as non-finite")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.bottomLeft = NAN_VALUE;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("a negative top-right radius is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.topRight = -1;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_RADIUS);
}

TEST_CASE("a negative bottom-right radius is rejected")
{
  auto list = render::DisplayList{};
  auto rect = validRect();
  rect.shape.radii.bottomRight = -1;
  support::addRect(list, rect);
  expectError(paintList(list), errors::NEGATIVE_RADIUS);
}

TEST_CASE("a gradient with a NaN start y is rejected as non-finite")
{
  auto gradient = linearGradient(0, 2);
  gradient.start.y = NAN_VALUE;
  expectError(paintGradient(gradient), errors::NON_FINITE);
}

TEST_CASE("a gradient with a NaN end x is rejected as non-finite")
{
  auto gradient = linearGradient(0, 2);
  gradient.end.x = NAN_VALUE;
  expectError(paintGradient(gradient), errors::NON_FINITE);
}

TEST_CASE("a gradient with a NaN end y is rejected as non-finite")
{
  auto gradient = linearGradient(0, 2);
  gradient.end.y = NAN_VALUE;
  expectError(paintGradient(gradient), errors::NON_FINITE);
}

TEST_CASE("a gradient with a NaN radius is rejected as non-finite")
{
  auto gradient = linearGradient(0, 2);
  gradient.radius = NAN_VALUE;
  expectError(paintGradient(gradient), errors::NON_FINITE);
}

TEST_CASE("a gradient whose first stop is past the stop list is rejected")
{
  expectError(paintGradient(linearGradient(3, 2)), errors::INVALID_REFERENCE);
}

TEST_CASE("a gradient of an unknown kind is rejected as an invalid gradient")
{
  auto gradient = linearGradient(0, 2);
  gradient.kind = std::bit_cast<render::GradientKind>(std::uint8_t{7});
  expectError(paintGradient(gradient), errors::INVALID_GRADIENT);
}

TEST_CASE("a shadow with a NaN vertical offset is rejected as non-finite")
{
  auto list = render::DisplayList{};
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 2,
                                                  .y = 2,
                                                  .width = 4,
                                                  .height = 4},
                               .radius = 0,
                               .offset = render::Point{.x = 0, .y = NAN_VALUE},
                               .blur = 2,
                               .spread = 0,
                               .color = support::color(0, 0, 0, 128),
                               .clip = support::everything(),
                           });
  expectError(paintList(list), errors::NON_FINITE);
}

TEST_CASE("an empty mask is accepted")
{
  auto list = render::DisplayList{};
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 0,
                             .height = 0,
                             .stride = 0,
                             .alpha = {},
                             .color = support::color(0, 0, 0, 255),
                             .clip = support::everything(),
                         });
  CHECK(paintList(list).has_value());
}

TEST_CASE("a primitive of an unknown kind is rejected")
{
  auto list = render::DisplayList{};
  list.order.push_back(render::PrimitiveRef{
      .kind = std::bit_cast<render::PrimitiveKind>(std::uint8_t{7}),
      .index = 0,
  });
  expectError(paintList(list), errors::INVALID_REFERENCE);
}
