#include "allocation-counter.hxx"
#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace
{
namespace render = nacar::render;
namespace support = nacar::render_test;

support::Canvas buildCanvas()
{
  return support::makeCanvas(64, 48);
}

render::DisplayList buildList(const std::array<std::uint8_t, 12>& alpha)
{
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = support::color(255, 0, 0, 255)},
      render::GradientStop{.offset = 1,
                           .color = support::color(0, 0, 255, 200)},
  };
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 10,
                                                  .y = 8,
                                                  .width = 30,
                                                  .height = 20},
                               .radius = 4,
                               .offset = render::Point{.x = 2, .y = 3},
                               .blur = 6,
                               .spread = 1,
                               .color = support::color(0, 0, 0, 160),
                               .clip = support::everything(),
                           });
  auto rect =
      support::solidRect(render::Box{.x = 6, .y = 4, .width = 40, .height = 30},
                         support::color(40, 200, 90, 180),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 8,
                                   .topRight = 0,
                                   .bottomRight = 8,
                                   .bottomLeft = 0};
  rect.borderWidth = 2;
  rect.borderColor = support::color(255, 255, 255, 200);
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 6, .y = 4},
      .end = render::Point{.x = 46, .y = 34},
      .radius = 0,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 2,
  };
  support::addRect(list, rect);
  support::addMask(list, render::MaskRecord{
                             .x = 20,
                             .y = 12,
                             .width = 4,
                             .height = 3,
                             .stride = 4,
                             .alpha = alpha,
                             .color = support::color(10, 30, 250, 255),
                             .clip = support::everything(),
                         });
  return list;
}

nacar::Result<void> paintFrame(const render::DisplayList& list,
                               support::Canvas& canvas)
{
  const auto damage = std::array<render::PixelRect, 2>{
      render::PixelRect{.x = 0, .y = 0, .width = 64, .height = 48},
      render::PixelRect{.x = 8, .y = 6, .width = 20, .height = 14},
  };
  return render::paint(render::PaintRequest{
      .list = list,
      .target = support::targetOf(canvas),
      .damage = damage,
  });
}
}

TEST_CASE("the counter observes allocations made by this executable")
{
  const auto before = nacar::test::allocationCount();
  auto probe = std::vector<std::uint8_t>(4096);
  std::uint8_t* volatile sink = probe.data();
  REQUIRE(sink != nullptr);
  CHECK(nacar::test::allocationCount() > before);
}

TEST_CASE("painting a display list allocates nothing, first time or again")
{
  const auto alpha = std::array<std::uint8_t, 12>{0,   64,  128, 255, 255, 255,
                                                  255, 255, 128, 64,  0,   255};
  auto canvas = buildCanvas();
  const auto list = buildList(alpha);

  const auto beforeFirst = nacar::test::allocationCount();
  REQUIRE(paintFrame(list, canvas).has_value());
  CHECK(nacar::test::allocationCount() == beforeFirst);

  const auto beforeSecond = nacar::test::allocationCount();
  REQUIRE(paintFrame(list, canvas).has_value());
  CHECK(nacar::test::allocationCount() == beforeSecond);
}
