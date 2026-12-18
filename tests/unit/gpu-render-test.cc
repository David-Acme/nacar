#include "gpu-test-support.hxx"
#include "gpu/device.hxx"
#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "render/gpu/gpu-renderer-errors.hxx"
#include "render/gpu/gpu-renderer.hxx"
#include "render/shadow.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace gpu_test = nacar::gpu_test;
namespace render = nacar::render;
namespace render_gpu = nacar::render_gpu;
namespace support = nacar::render_test;

constexpr std::uint32_t WIDTH = 64;
constexpr std::uint32_t HEIGHT = 48;
constexpr int FILL_RECORD_TOLERANCE = 2;
constexpr int GRADIENT_RECORD_TOLERANCE = 4;
constexpr int BORDERED_RECORD_TOLERANCE = 5;
constexpr int BORDERED_GRADIENT_RECORD_TOLERANCE = 7;
constexpr std::uint32_t SWEEP_WIDTH = 256;
constexpr std::uint32_t SWEEP_HEIGHT = 64;
constexpr std::size_t RGBA_BYTES = 4;
constexpr std::uint32_t MANY_RECTS = 10000;
constexpr float BOUNDS_MARGIN = 1.0F;
constexpr float GRADIENT_RADIUS = 12.0F;
constexpr float GRADIENT_START_TURN = 0.25F;

struct PixelPosition
{
  std::uint32_t x = 0;
  std::uint32_t y = 0;
};

struct GradientRect
{
  render::Box box;
  render::GradientKind kind = render::GradientKind::linear;
  render::Point start;
  render::Point end;
  std::vector<render::GradientStop> stops;
};

struct ShadowCase
{
  render::Box box;
  float radius = 0;
  float blur = 0;
  float spread = 0;
  render::Point offset;
};

struct Target
{
  std::uint32_t width = WIDTH;
  std::uint32_t height = HEIGHT;
};

struct GpuFrame
{
  std::vector<std::uint8_t> pixels;
  gpu::DeviceStatistics statistics;
};

GpuFrame renderOnGpu(const render::DisplayList& list, Target target)
{
  auto device = gpu_test::requireDevice();
  auto renderer = render_gpu::Renderer::create(device);
  REQUIRE(renderer.has_value());
  auto surface = device.createRenderTarget(target.width, target.height);
  REQUIRE(surface.has_value());
  REQUIRE(renderer->paint(list, *surface).has_value());
  auto frame = GpuFrame{
      .pixels = std::vector<std::uint8_t>(
          static_cast<std::size_t>(target.width) * target.height * RGBA_BYTES),
      .statistics = device.statistics(),
  };
  REQUIRE(device.readback(*surface, frame.pixels).has_value());
  return frame;
}

int toleranceOf(const render::RectRecord& rect)
{
  const auto bordered = rect.borderWidth > 0.0F && rect.borderColor.alpha > 0;
  const auto gradient = rect.fill.gradient.has_value();
  if (bordered) {
    return gradient ? BORDERED_GRADIENT_RECORD_TOLERANCE
                    : BORDERED_RECORD_TOLERANCE;
  }
  return gradient ? GRADIENT_RECORD_TOLERANCE : FILL_RECORD_TOLERANCE;
}

std::vector<int> toleranceEachPixel(const render::DisplayList& list,
                                    Target target)
{
  auto tolerance =
      std::vector<int>(static_cast<std::size_t>(target.width) * target.height,
                       0);
  for (const auto& ref : list.order) {
    auto left = 0.0F;
    auto top = 0.0F;
    auto right = 0.0F;
    auto bottom = 0.0F;
    auto recordTolerance = FILL_RECORD_TOLERANCE;
    if (ref.kind == render::PrimitiveKind::rect) {
      const auto& rect = list.rects[ref.index];
      const auto& box = rect.shape.box;
      left = box.x - BOUNDS_MARGIN;
      top = box.y - BOUNDS_MARGIN;
      right = box.x + box.width + BOUNDS_MARGIN;
      bottom = box.y + box.height + BOUNDS_MARGIN;
      recordTolerance = toleranceOf(rect);
    }
    else {
      const auto reach = render::shadowReach(list.shadows[ref.index]);
      left = static_cast<float>(reach.left) - BOUNDS_MARGIN;
      top = static_cast<float>(reach.top) - BOUNDS_MARGIN;
      right = static_cast<float>(reach.right) + BOUNDS_MARGIN;
      bottom = static_cast<float>(reach.bottom) + BOUNDS_MARGIN;
    }
    for (auto y = std::max(0, static_cast<int>(std::floor(top)));
         y < std::min(static_cast<int>(target.height),
                      static_cast<int>(std::ceil(bottom)));
         ++y) {
      for (auto x = std::max(0, static_cast<int>(std::floor(left)));
           x < std::min(static_cast<int>(target.width),
                        static_cast<int>(std::ceil(right)));
           ++x) {
        tolerance[static_cast<std::size_t>(y) * target.width +
                  static_cast<std::size_t>(x)] += recordTolerance;
      }
    }
  }
  return tolerance;
}

std::vector<int> pixelOf(const std::vector<std::uint8_t>& pixels,
                         PixelPosition at)
{
  const auto offset =
      (static_cast<std::size_t>(at.y) * WIDTH + at.x) * RGBA_BYTES;
  return std::vector<int>{pixels[offset], pixels[offset + 1],
                          pixels[offset + 2], pixels[offset + 3]};
}

int requireMatchesReferenceOn(const render::DisplayList& list, Target target)
{
  auto canvas = support::makeCanvas(target.width, target.height);
  std::ranges::fill(canvas.pixels, std::byte{0});
  REQUIRE(support::paintWhole(list, canvas).has_value());
  const auto gpu = renderOnGpu(list, target);
  REQUIRE(gpu.pixels.size() == canvas.pixels.size());
  const auto tolerance = toleranceEachPixel(list, target);
  auto worst = 0;
  auto failures = 0;
  for (std::size_t pixel = 0; pixel < tolerance.size(); ++pixel) {
    for (std::size_t channel = 0; channel < RGBA_BYTES; ++channel) {
      const auto index = pixel * RGBA_BYTES + channel;
      const auto expected = std::to_integer<std::uint8_t>(canvas.pixels[index]);
      const auto difference = std::abs(int{gpu.pixels[index]} - int{expected});
      worst = std::max(worst, difference);
      if (difference > tolerance[pixel]) {
        ++failures;
      }
    }
  }
  INFO("worst channel difference from the CPU reference: " << worst);
  INFO("channels over the per-record bound: " << failures);
  CHECK(failures == 0);
  return worst;
}

void requireMatchesReference(const render::DisplayList& list)
{
  requireMatchesReferenceOn(list, Target{});
}

void requireExact(const std::vector<int>& actual,
                  const std::vector<int>& expected)
{
  for (std::size_t channel = 0; channel < RGBA_BYTES; ++channel) {
    INFO("channel " << channel);
    CHECK(actual[channel] == expected[channel]);
  }
}

void requireNear(const std::vector<int>& actual,
                 const std::vector<int>& expected)
{
  for (std::size_t channel = 0; channel < RGBA_BYTES; ++channel) {
    INFO("channel " << channel);
    CHECK(std::abs(actual[channel] - expected[channel]) <=
          FILL_RECORD_TOLERANCE);
  }
}

void addGradientRect(render::DisplayList& list, GradientRect rect)
{
  const auto first = static_cast<std::uint32_t>(list.stops.size());
  list.stops.insert(list.stops.end(), rect.stops.begin(), rect.stops.end());
  auto filled = support::solidRect(rect.box, support::color(0, 0, 0, 0),
                                   support::everything());
  filled.fill.gradient = render::Gradient{
      .kind = rect.kind,
      .start = rect.start,
      .end = rect.end,
      .radius = GRADIENT_RADIUS,
      .startTurn = GRADIENT_START_TURN,
      .firstStop = first,
      .stopCount = static_cast<std::uint32_t>(rect.stops.size()),
  };
  support::addRect(list, filled);
}

std::vector<render::GradientStop> stopsOf(std::size_t count)
{
  auto stops = std::vector<render::GradientStop>{};
  for (std::size_t index = 0; index < count; ++index) {
    const auto offset =
        count == 1 ? 0.0F
                   : static_cast<float>(index) / static_cast<float>(count - 1);
    const auto level = static_cast<std::uint8_t>(40 + index * 27);
    stops.push_back(render::GradientStop{
        .offset = offset,
        .color = support::color(level, static_cast<std::uint8_t>(255 - level),
                                static_cast<std::uint8_t>(90 + index * 11),
                                static_cast<std::uint8_t>(255 - index * 20)),
    });
  }
  return stops;
}

render::ShadowRecord shadowOf(ShadowCase shadow)
{
  return render::ShadowRecord{
      .box = shadow.box,
      .radius = shadow.radius,
      .offset = shadow.offset,
      .blur = shadow.blur,
      .spread = shadow.spread,
      .color = support::color(20, 30, 60, 200),
      .clip = support::everything(),
  };
}
}

TEST_CASE("solid rect with fractional edges matches the CPU reference and the "
          "edge coverage")
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 4.5F,
                                                        .y = 3.25F,
                                                        .width = 30.5F,
                                                        .height = 20.75F},
                                            support::color(40, 200, 90, 255),
                                            support::everything()));
  requireMatchesReference(list);
  const auto gpu = renderOnGpu(list, Target{});
  requireExact(pixelOf(gpu.pixels, PixelPosition{.x = 10, .y = 8}),
               {40, 200, 90, 255});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 0, .y = 0}), {0, 0, 0, 0});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 4, .y = 10}),
              {20, 100, 45, 128});
}

TEST_CASE("per-corner radii match the CPU reference and clip the corners")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 2, .y = 2, .width = 40, .height = 30},
                         support::color(30, 120, 220, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 8,
                                   .topRight = 0,
                                   .bottomRight = 12,
                                   .bottomLeft = 4};
  support::addRect(list, rect);
  requireMatchesReference(list);
  const auto gpu = renderOnGpu(list, Target{});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 2, .y = 2}), {0, 0, 0, 0});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 10, .y = 10}),
              {30, 120, 220, 255});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 41, .y = 2}),
              {30, 120, 220, 255});
}

TEST_CASE("every combination of rounded and square corners matches the CPU "
          "reference")
{
  for (auto mask = 0U; mask < 16U; ++mask) {
    INFO("corner mask " << mask);
    auto list = render::DisplayList{};
    auto rect = support::solidRect(render::Box{.x = 5.5F,
                                               .y = 4.5F,
                                               .width = 30,
                                               .height = 24},
                                   support::color(90, 160, 70, 230),
                                   support::everything());
    rect.shape.radii = render::Radii{
        .topLeft = (mask & 1U) != 0 ? 7.0F : 0.0F,
        .topRight = (mask & 2U) != 0 ? 7.0F : 0.0F,
        .bottomRight = (mask & 4U) != 0 ? 7.0F : 0.0F,
        .bottomLeft = (mask & 8U) != 0 ? 7.0F : 0.0F,
    };
    support::addRect(list, rect);
    requireMatchesReference(list);
  }
}

TEST_CASE("radii larger than the box are scaled like the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 6, .y = 6, .width = 20, .height = 10},
                         support::color(200, 90, 20, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 30,
                                   .topRight = 30,
                                   .bottomRight = 30,
                                   .bottomLeft = 30};
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE("a border ring matches the CPU reference and sits over the fill")
{
  auto list = render::DisplayList{};
  auto rect = support::solidRect(render::Box{.x = 10,
                                             .y = 6,
                                             .width = 30,
                                             .height = 24},
                                 support::color(30, 60, 220, 255),
                                 support::everything());
  rect.shape.radii = render::Radii{.topLeft = 6,
                                   .topRight = 6,
                                   .bottomRight = 6,
                                   .bottomLeft = 6};
  rect.borderWidth = 3;
  rect.borderColor = support::color(255, 255, 255, 200);
  support::addRect(list, rect);
  requireMatchesReference(list);
  const auto gpu = renderOnGpu(list, Target{});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 20, .y = 7}),
              {206, 213, 247, 255});
  requireExact(pixelOf(gpu.pixels, PixelPosition{.x = 20, .y = 15}),
               {30, 60, 220, 255});
}

TEST_CASE("a border thicker than the corner radius matches the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect = support::solidRect(render::Box{.x = 3.5F,
                                             .y = 2.5F,
                                             .width = 26,
                                             .height = 18},
                                 support::color(10, 140, 150, 255),
                                 support::everything());
  rect.shape.radii = render::Radii{.topLeft = 2,
                                   .topRight = 2,
                                   .bottomRight = 2,
                                   .bottomLeft = 2};
  rect.borderWidth = 5;
  rect.borderColor = support::color(250, 40, 20, 180);
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE("a rounded clip cuts fills and borders like the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 64, .height = 48},
                         support::color(200, 50, 50, 255),
                         render::RoundedRect{.box = render::Box{.x = 12,
                                                                .y = 10,
                                                                .width = 28,
                                                                .height = 20},
                                             .radii =
                                                 render::Radii{.topLeft = 9,
                                                               .topRight = 9,
                                                               .bottomRight = 9,
                                                               .bottomLeft =
                                                                   9}});
  rect.borderWidth = 2;
  rect.borderColor = support::color(0, 0, 0, 255);
  rect.shape.radii = render::Radii{};
  support::addRect(list, rect);
  requireMatchesReference(list);
  const auto gpu = renderOnGpu(list, Target{});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 0, .y = 0}), {0, 0, 0, 0});
  requireNear(pixelOf(gpu.pixels, PixelPosition{.x = 12, .y = 10}),
              {0, 0, 0, 0});
  requireExact(pixelOf(gpu.pixels, PixelPosition{.x = 20, .y = 20}),
               {200, 50, 50, 255});
}

TEST_CASE("translucent rects over each other composite like the CPU reference")
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 5,
                                                        .y = 5,
                                                        .width = 30,
                                                        .height = 30},
                                            support::color(255, 0, 0, 128),
                                            support::everything()));
  support::addRect(list, support::solidRect(render::Box{.x = 20,
                                                        .y = 15,
                                                        .width = 30,
                                                        .height = 25},
                                            support::color(0, 0, 255, 128),
                                            support::everything()));
  requireMatchesReference(list);
  const auto gpu = renderOnGpu(list, Target{});
  requireExact(pixelOf(gpu.pixels, PixelPosition{.x = 25, .y = 20}),
               {64, 0, 128, 192});
}

TEST_CASE("a single corner arc that crosses the centre line matches the CPU "
          "reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 9, .height = 9},
                         support::color(30, 120, 220, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 9,
                                   .topRight = 0,
                                   .bottomRight = 0,
                                   .bottomLeft = 0};
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE("two corner arcs that cross the centre line form a lens like the CPU "
          "reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 9, .height = 9},
                         support::color(30, 120, 220, 255),
                         support::everything());
  rect.shape.radii = render::Radii{.topLeft = 9,
                                   .topRight = 0,
                                   .bottomRight = 9,
                                   .bottomLeft = 0};
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE(
    "each gradient kind with two and eight stops matches the CPU reference")
{
  for (const auto kind :
       {render::GradientKind::linear, render::GradientKind::radial,
        render::GradientKind::conic}) {
    for (const auto count : {std::size_t{2}, std::size_t{8}}) {
      INFO("kind " << static_cast<int>(kind) << " stops " << count);
      auto list = render::DisplayList{};
      addGradientRect(list, GradientRect{
                                .box = render::Box{.x = 3.5F,
                                                   .y = 2,
                                                   .width = 50,
                                                   .height = 40},
                                .kind = kind,
                                .start = render::Point{.x = 8, .y = 6},
                                .end = render::Point{.x = 46, .y = 38},
                                .stops = stopsOf(count),
                            });
      requireMatchesReference(list);
    }
  }
}

TEST_CASE("gradient stops with translucent colours interpolate premultiplied")
{
  auto list = render::DisplayList{};
  addGradientRect(
      list,
      GradientRect{
          .box = render::Box{.x = 2, .y = 2, .width = 58, .height = 44},
          .kind = render::GradientKind::linear,
          .start = render::Point{.x = 2, .y = 2},
          .end = render::Point{.x = 60, .y = 2},
          .stops = {render::GradientStop{.offset = 0.0F,
                                         .color = support::color(255, 0, 0, 0)},
                    render::GradientStop{.offset = 1.0F,
                                         .color =
                                             support::color(0, 0, 255, 255)}},
      });
  requireMatchesReference(list);
}

TEST_CASE("a rounded gradient rect with a border matches the CPU reference")
{
  auto list = render::DisplayList{};
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 40, .height = 30},
                         support::color(0, 0, 0, 0), support::everything());
  rect.shape.radii = render::Radii{.topLeft = 10,
                                   .topRight = 4,
                                   .bottomRight = 10,
                                   .bottomLeft = 4};
  rect.borderWidth = 2;
  rect.borderColor = support::color(20, 20, 20, 200);
  for (const auto& stop : stopsOf(3)) {
    list.stops.push_back(stop);
  }
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::radial,
      .start = render::Point{.x = 24, .y = 19},
      .end = render::Point{.x = 0, .y = 0},
      .radius = GRADIENT_RADIUS,
      .startTurn = GRADIENT_START_TURN,
      .firstStop = 0,
      .stopCount = 3,
  };
  support::addRect(list, rect);
  requireMatchesReference(list);
}

TEST_CASE("shadows with zero, small and large blur match the CPU reference")
{
  for (const auto blur : {0.0F, 4.0F, 30.0F}) {
    INFO("blur " << blur);
    auto list = render::DisplayList{};
    support::addShadow(list, shadowOf(ShadowCase{
                                 .box = render::Box{.x = 20,
                                                    .y = 14,
                                                    .width = 18,
                                                    .height = 16},
                                 .radius = 5.0F,
                                 .blur = blur,
                                 .spread = 0.0F,
                                 .offset = render::Point{.x = 1, .y = 2},
                             }));
    requireMatchesReference(list);
  }
}

TEST_CASE("a gradient across every colour level under anti-aliased edges stays "
          "within the derived bound")
{
  auto list = render::DisplayList{};
  for (std::uint32_t row = 0; row < 8; ++row) {
    const auto fraction = static_cast<float>(row) / 8.0F;
    addGradientRect(
        list,
        GradientRect{
            .box =
                render::Box{.x = fraction,
                            .y = 1.0F + 7.5F * static_cast<float>(row) +
                                 fraction,
                            .width = static_cast<float>(SWEEP_WIDTH) - fraction,
                            .height = 5.0F},
            .kind = render::GradientKind::linear,
            .start = render::Point{.x = 0.0F, .y = 0.0F},
            .end =
                render::Point{.x = static_cast<float>(SWEEP_WIDTH), .y = 0.0F},
            .stops = {render::GradientStop{.offset = 0.0F,
                                           .color =
                                               support::color(0, 0, 0, 255)},
                      render::GradientStop{.offset = 1.0F,
                                           .color = support::color(255, 255,
                                                                   255, 255)}},
        });
  }
  const auto worst =
      requireMatchesReferenceOn(list, Target{.width = SWEEP_WIDTH,
                                             .height = SWEEP_HEIGHT});
  WARN("measured worst channel difference in the gradient sweep: "
       << worst << " (derived bound " << GRADIENT_RECORD_TOLERANCE << ")");
}

TEST_CASE("shadows with positive and negative spread match the CPU reference")
{
  for (const auto spread : {3.0F, -2.0F}) {
    INFO("spread " << spread);
    auto list = render::DisplayList{};
    support::addShadow(list, shadowOf(ShadowCase{
                                 .box = render::Box{.x = 18,
                                                    .y = 12,
                                                    .width = 24,
                                                    .height = 18},
                                 .radius = 6.0F,
                                 .blur = 8.0F,
                                 .spread = spread,
                                 .offset = render::Point{.x = -2, .y = 3},
                             }));
    requireMatchesReference(list);
  }
}

TEST_CASE(
    "overlapping translucent records in interleaved kinds keep painter's order")
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 6,
                                                        .y = 6,
                                                        .width = 30,
                                                        .height = 24},
                                            support::color(255, 0, 0, 150),
                                            support::everything()));
  support::addShadow(list, shadowOf(ShadowCase{
                               .box = render::Box{.x = 14,
                                                  .y = 10,
                                                  .width = 30,
                                                  .height = 22},
                               .radius = 4.0F,
                               .blur = 6.0F,
                               .spread = 1.0F,
                               .offset = render::Point{.x = 3, .y = 3},
                           }));
  support::addRect(list, support::solidRect(render::Box{.x = 18,
                                                        .y = 14,
                                                        .width = 30,
                                                        .height = 20},
                                            support::color(0, 0, 255, 120),
                                            support::everything()));
  support::addShadow(list, shadowOf(ShadowCase{
                               .box = render::Box{.x = 10,
                                                  .y = 8,
                                                  .width = 20,
                                                  .height = 18},
                               .radius = 3.0F,
                               .blur = 10.0F,
                               .spread = 0.0F,
                               .offset = render::Point{.x = 0, .y = 0},
                           }));
  support::addRect(list, support::solidRect(render::Box{.x = 12,
                                                        .y = 10,
                                                        .width = 18,
                                                        .height = 12},
                                            support::color(0, 200, 0, 90),
                                            support::everything()));
  requireMatchesReference(list);
}

TEST_CASE("a clip cuts every kind of record like the CPU reference")
{
  const auto clip = render::RoundedRect{
      .box = render::Box{.x = 8, .y = 6, .width = 40, .height = 30},
      .radii = render::Radii{.topLeft = 10,
                             .topRight = 10,
                             .bottomRight = 10,
                             .bottomLeft = 10},
  };
  auto list = render::DisplayList{};
  support::addRect(list,
                   support::solidRect(render::Box{.x = 0,
                                                  .y = 0,
                                                  .width = 64,
                                                  .height = 48},
                                      support::color(80, 80, 200, 255), clip));
  const auto conic = GradientRect{
      .box = render::Box{.x = 0, .y = 0, .width = 64, .height = 48},
      .kind = render::GradientKind::conic,
      .start = render::Point{.x = 28, .y = 21},
      .end = render::Point{.x = 0, .y = 0},
      .stops = stopsOf(4),
  };
  addGradientRect(list, conic);
  support::addShadow(list, shadowOf(ShadowCase{
                               .box = render::Box{.x = 12,
                                                  .y = 10,
                                                  .width = 30,
                                                  .height = 20},
                               .radius = 6.0F,
                               .blur = 12.0F,
                               .spread = 2.0F,
                               .offset = render::Point{.x = 2, .y = 2},
                           }));
  requireMatchesReference(list);
}

TEST_CASE("a frame of ten thousand rects is one draw and one upload")
{
  auto list = render::DisplayList{};
  for (auto index = std::uint32_t{0}; index < MANY_RECTS; ++index) {
    const auto column = static_cast<float>(index % 100U);
    const auto rowIndex = index / 100U;
    const auto row = static_cast<float>(rowIndex);
    support::addRect(list, support::solidRect(render::Box{.x = column * 0.6F,
                                                          .y = row * 0.4F,
                                                          .width = 5.0F,
                                                          .height = 4.0F},
                                              support::color(10, 200, 30, 90),
                                              support::everything()));
  }
  const auto gpu = renderOnGpu(list, Target{});
  CHECK(gpu.statistics.passes == 1);
  CHECK(gpu.statistics.draws == 1);
  CHECK(gpu.statistics.uploads == 1);
}

TEST_CASE("a frame that interleaves kinds draws one call per consecutive run")
{
  auto list = render::DisplayList{};
  support::addRect(list, support::solidRect(render::Box{.x = 1,
                                                        .y = 1,
                                                        .width = 10,
                                                        .height = 10},
                                            support::color(255, 0, 0, 255),
                                            support::everything()));
  support::addRect(list, support::solidRect(render::Box{.x = 2,
                                                        .y = 2,
                                                        .width = 10,
                                                        .height = 10},
                                            support::color(0, 255, 0, 255),
                                            support::everything()));
  support::addShadow(list, shadowOf(ShadowCase{
                               .box = render::Box{.x = 4,
                                                  .y = 4,
                                                  .width = 10,
                                                  .height = 10},
                               .radius = 2.0F,
                               .blur = 4.0F,
                               .spread = 0.0F,
                               .offset = render::Point{.x = 0, .y = 0},
                           }));
  support::addRect(list, support::solidRect(render::Box{.x = 8,
                                                        .y = 8,
                                                        .width = 10,
                                                        .height = 10},
                                            support::color(0, 0, 255, 255),
                                            support::everything()));
  const auto gpu = renderOnGpu(list, Target{});
  CHECK(gpu.statistics.draws == 3);
  CHECK(gpu.statistics.uploads == 2);
  requireMatchesReference(list);
}

TEST_CASE("a list that contains a mask is refused by the GPU renderer")
{
  auto list = render::DisplayList{};
  const auto alpha = std::vector<std::uint8_t>(4, 255);
  support::addMask(list, render::MaskRecord{
                             .x = 0,
                             .y = 0,
                             .width = 2,
                             .height = 2,
                             .stride = 2,
                             .alpha = alpha,
                             .color = support::color(0, 0, 0, 255),
                             .clip = support::everything(),
                         });
  auto device = gpu_test::requireDevice();
  auto renderer = render_gpu::Renderer::create(device);
  REQUIRE(renderer.has_value());
  auto target = device.createRenderTarget(WIDTH, HEIGHT);
  REQUIRE(target.has_value());
  CHECK(gpu_test::failedWith(renderer->paint(list, *target),
                             nacar::render_gpu_errors::MASK_UNSUPPORTED));
}
