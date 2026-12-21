#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "renderGoldenFiles.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
namespace render = nacar::render;
namespace support = nacar::render_test;

constexpr std::uint32_t SIZE = 32;
constexpr std::uint32_t MASK_WIDTH = 16;
constexpr std::uint32_t MASK_HEIGHT = 12;
constexpr std::size_t MASK_COUNT =
    static_cast<std::size_t>(MASK_WIDTH) * MASK_HEIGHT;
constexpr const char* UPDATE_VARIABLE = "NACAR_RENDER_UPDATE_GOLDENS";

constexpr std::array<std::uint8_t, MASK_COUNT> makeMaskAlpha()
{
  auto alpha = std::array<std::uint8_t, MASK_COUNT>{};
  auto index = std::size_t{0};
  for (auto& value : alpha) {
    value = static_cast<std::uint8_t>(
        (index * 73U + (index / MASK_WIDTH) * 41U) % 256U);
    ++index;
  }
  return alpha;
}

inline constexpr auto MASK_ALPHA = makeMaskAlpha();

render::RoundedRect roundedClip(render::Box box, float radius)
{
  return render::RoundedRect{
      .box = box,
      .radii = render::Radii{.topLeft = radius,
                             .topRight = radius,
                             .bottomRight = radius,
                             .bottomLeft = radius},
  };
}

render::DisplayList borderedScene()
{
  auto list = render::DisplayList{};
  auto rect = support::solidRect(
      render::Box{.x = 3, .y = 3, .width = 24, .height = 22},
      support::color(200, 60, 30, 160),
      roundedClip(render::Box{.x = 1, .y = 1, .width = 30, .height = 30}, 6));
  rect.shape.radii = render::Radii{.topLeft = 6,
                                   .topRight = 2,
                                   .bottomRight = 9,
                                   .bottomLeft = 0};
  rect.borderWidth = 3;
  rect.borderColor = support::color(20, 40, 200, 230);
  support::addRect(list, rect);
  return list;
}

render::DisplayList linearScene()
{
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = support::color(255, 40, 0, 255)},
      render::GradientStop{.offset = 0.4F,
                           .color = support::color(0, 200, 120, 128)},
      render::GradientStop{.offset = 1,
                           .color = support::color(20, 20, 255, 255)},
  };
  auto rect =
      support::solidRect(render::Box{.x = 2, .y = 2, .width = 28, .height = 28},
                         support::color(0, 0, 0, 255), support::everything());
  rect.shape.radii = render::Radii{.topLeft = 5,
                                   .topRight = 5,
                                   .bottomRight = 5,
                                   .bottomLeft = 5};
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::linear,
      .start = render::Point{.x = 2, .y = 2},
      .end = render::Point{.x = 30, .y = 20},
      .radius = 0,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 3,
  };
  support::addRect(list, rect);
  return list;
}

render::DisplayList radialScene()
{
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = support::color(255, 255, 255, 255)},
      render::GradientStop{.offset = 0.5F,
                           .color = support::color(255, 0, 0, 200)},
      render::GradientStop{.offset = 1, .color = support::color(0, 0, 255, 0)},
  };
  auto rect =
      support::solidRect(render::Box{.x = 0, .y = 0, .width = 32, .height = 32},
                         support::color(0, 0, 0, 255), support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::radial,
      .start = render::Point{.x = 12, .y = 10},
      .end = render::Point{},
      .radius = 20,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 3,
  };
  support::addRect(list, rect);
  return list;
}

render::DisplayList conicScene()
{
  auto list = render::DisplayList{};
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = support::color(255, 0, 0, 255)},
      render::GradientStop{.offset = 0.3F,
                           .color = support::color(255, 255, 0, 255)},
      render::GradientStop{.offset = 0.6F,
                           .color = support::color(0, 255, 0, 255)},
      render::GradientStop{.offset = 1,
                           .color = support::color(0, 0, 255, 255)},
  };
  auto rect =
      support::solidRect(render::Box{.x = 4, .y = 4, .width = 24, .height = 24},
                         support::color(0, 0, 0, 255), support::everything());
  rect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::conic,
      .start = render::Point{.x = 16, .y = 16},
      .end = render::Point{},
      .radius = 0,
      .startTurn = 0.1F,
      .firstStop = 0,
      .stopCount = 4,
  };
  support::addRect(list, rect);
  return list;
}

void addShadowAndBox(render::DisplayList& list)
{
  support::addShadow(list, render::ShadowRecord{
                               .box = render::Box{.x = 6,
                                                  .y = 8,
                                                  .width = 14,
                                                  .height = 12},
                               .radius = 4,
                               .offset = render::Point{.x = 3, .y = 2},
                               .blur = 5,
                               .spread = 1,
                               .color = support::color(0, 0, 0, 170),
                               .clip = support::everything(),
                           });
  support::addRect(list, support::solidRect(render::Box{.x = 7,
                                                        .y = 7,
                                                        .width = 14,
                                                        .height = 12},
                                            support::color(240, 240, 240, 255),
                                            support::everything()));
}

render::DisplayList shadowScene()
{
  auto list = render::DisplayList{};
  addShadowAndBox(list);
  return list;
}

void addMask(render::DisplayList& list)
{
  support::addMask(list, render::MaskRecord{
                             .x = 5,
                             .y = 8,
                             .width = MASK_WIDTH,
                             .height = MASK_HEIGHT,
                             .stride = MASK_WIDTH,
                             .alpha = MASK_ALPHA,
                             .color = support::color(30, 220, 90, 200),
                             .clip = roundedClip(render::Box{.x = 4,
                                                             .y = 4,
                                                             .width = 20,
                                                             .height = 24},
                                                 5),
                         });
}

render::DisplayList maskScene()
{
  auto list = render::DisplayList{};
  addMask(list);
  return list;
}

render::DisplayList mixedScene()
{
  auto list = render::DisplayList{};
  addShadowAndBox(list);
  auto radialRect = support::solidRect(
      render::Box{.x = 10, .y = 2, .width = 20, .height = 16},
      support::color(0, 0, 0, 255),
      roundedClip(render::Box{.x = 0, .y = 0, .width = 32, .height = 32}, 0));
  list.stops = std::vector<render::GradientStop>{
      render::GradientStop{.offset = 0,
                           .color = support::color(255, 200, 0, 220)},
      render::GradientStop{.offset = 1,
                           .color = support::color(120, 0, 160, 255)},
  };
  radialRect.fill.gradient = render::Gradient{
      .kind = render::GradientKind::radial,
      .start = render::Point{.x = 20, .y = 10},
      .end = render::Point{},
      .radius = 12,
      .startTurn = 0,
      .firstStop = 0,
      .stopCount = 2,
  };
  radialRect.shape.radii = render::Radii{.topLeft = 8,
                                         .topRight = 0,
                                         .bottomRight = 8,
                                         .bottomLeft = 0};
  radialRect.borderWidth = 1.5F;
  radialRect.borderColor = support::color(255, 255, 255, 120);
  support::addRect(list, radialRect);
  addMask(list);
  return list;
}

struct GoldenScene
{
  std::string_view name;
  render::DisplayList (*build)();
};

const auto SCENES = std::array<GoldenScene, 7>{
    GoldenScene{.name = "rect-border.rgba", .build = borderedScene},
    GoldenScene{.name = "rect-linear.rgba", .build = linearScene},
    GoldenScene{.name = "rect-radial.rgba", .build = radialScene},
    GoldenScene{.name = "rect-conic.rgba", .build = conicScene},
    GoldenScene{.name = "shadow.rgba", .build = shadowScene},
    GoldenScene{.name = "mask.rgba", .build = maskScene},
    GoldenScene{.name = "mixed.rgba", .build = mixedScene},
};

std::optional<std::string> environmentText(const char* name)
{
  const auto* const value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string{value};
}

std::span<const std::uint8_t> goldenBytes(std::string_view name)
{
  for (const auto& file : nacar::test::renderGoldenFiles()) {
    if (file.name == name) {
      return file.bytes;
    }
  }
  return {};
}

void writeImage(const std::filesystem::path& file,
                const std::vector<std::byte>& pixels)
{
  auto bytes = std::vector<char>(pixels.size());
  std::ranges::transform(pixels, bytes.begin(), [](std::byte value) {
    return static_cast<char>(value);
  });
  auto stream = std::ofstream{file, std::ios::binary | std::ios::trunc};
  stream.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

bool matchesGolden(std::span<const std::uint8_t> expected,
                   const std::vector<std::byte>& actual)
{
  return expected.size() == actual.size() &&
         std::equal(expected.begin(), expected.end(), actual.begin(),
                    [](std::uint8_t golden, std::byte pixel) {
                      return golden == std::to_integer<std::uint8_t>(pixel);
                    });
}
}

TEST_CASE("every golden scene renders to its embedded golden bytes")
{
  const auto updateDirectory = environmentText(UPDATE_VARIABLE);
  for (const auto& scene : SCENES) {
    INFO("golden " << scene.name);
    auto canvas = support::makeCanvas(SIZE, SIZE);
    const auto list = scene.build();
    REQUIRE(support::paintWhole(list, canvas).has_value());
    if (updateDirectory) {
      writeImage(std::filesystem::path{*updateDirectory} /
                     std::string{scene.name},
                 canvas.pixels);
      continue;
    }
    if (!matchesGolden(goldenBytes(scene.name), canvas.pixels)) {
      const auto actual = std::filesystem::temp_directory_path() /
                          ("actual-" + std::string{scene.name});
      writeImage(actual, canvas.pixels);
      FAIL("golden " << scene.name << " differs, the actual image is at "
                     << actual.string());
    }
  }
}

TEST_CASE("the golden scenes are the size the goldens were written at")
{
  for (const auto& scene : SCENES) {
    INFO("golden " << scene.name);
    CHECK(goldenBytes(scene.name).size() ==
          static_cast<std::size_t>(SIZE) * SIZE * 4);
  }
}
