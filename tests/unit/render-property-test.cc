#include "property.hxx"
#include "render-canvas.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
namespace render = nacar::render;
namespace support = nacar::render_test;
using nacar::test::SeededRandom;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;

constexpr std::uint64_t PREMULTIPLIED_SEED = 20261501;
constexpr std::uint64_t DAMAGE_SEED = 20261502;
constexpr std::uint32_t PROPERTY_SIZE = 24;
constexpr std::int64_t FRACTION_STEPS = 1000;

struct Case
{
  render::DisplayList list;
  render::PixelRect damage;
};

float fraction(SeededRandom& random)
{
  return static_cast<float>(random.between(0, FRACTION_STEPS)) /
         static_cast<float>(FRACTION_STEPS);
}

struct CoordinateSpec
{
  SeededRandom& random;
  std::int64_t low = 0;
  std::int64_t high = 0;
};

float coordinate(CoordinateSpec spec)
{
  const auto [random, low, high] = spec;
  return static_cast<float>(random.between(low, high));
}

render::Color randomColor(SeededRandom& random)
{
  return support::color(static_cast<std::uint8_t>(random.between(0, 255)),
                        static_cast<std::uint8_t>(random.between(0, 255)),
                        static_cast<std::uint8_t>(random.between(0, 255)),
                        static_cast<std::uint8_t>(random.between(0, 255)));
}

render::RoundedRect randomShape(SeededRandom& random)
{
  const auto width =
      coordinate(CoordinateSpec{.random = random, .low = 0, .high = 30});
  const auto height =
      coordinate(CoordinateSpec{.random = random, .low = 0, .high = 30});
  const auto half = std::min(width, height) * 0.5F;
  return render::RoundedRect{
      .box = render::Box{.x = coordinate(CoordinateSpec{.random = random,
                                                        .low = -4,
                                                        .high = 28}),
                         .y = coordinate(CoordinateSpec{.random = random,
                                                        .low = -4,
                                                        .high = 28}),
                         .width = width,
                         .height = height},
      .radii = render::Radii{.topLeft = fraction(random) * half,
                             .topRight = fraction(random) * half,
                             .bottomRight = fraction(random) * half,
                             .bottomLeft = fraction(random) * half},
  };
}

render::Gradient randomGradient(SeededRandom& random, render::DisplayList& list)
{
  const auto stopCount = static_cast<std::size_t>(random.between(2, 4));
  auto offsets = std::vector<float>{};
  for (auto index = std::size_t{0}; index < stopCount; ++index) {
    offsets.push_back(fraction(random));
  }
  std::ranges::sort(offsets);
  const auto firstStop = static_cast<std::uint32_t>(list.stops.size());
  for (const auto offset : offsets) {
    list.stops.push_back(
        render::GradientStop{.offset = offset, .color = randomColor(random)});
  }
  const auto kind = static_cast<render::GradientKind>(random.between(0, 2));
  const auto start = render::Point{
      .x = coordinate(CoordinateSpec{.random = random, .low = -4, .high = 28}),
      .y = coordinate(CoordinateSpec{.random = random, .low = -4, .high = 28})};
  return render::Gradient{
      .kind = kind,
      .start = start,
      .end = render::Point{.x = start.x + 20.0F, .y = start.y + 5.0F},
      .radius =
          1.0F +
          coordinate(CoordinateSpec{.random = random, .low = 0, .high = 30}),
      .startTurn = fraction(random),
      .firstStop = firstStop,
      .stopCount = static_cast<std::uint32_t>(stopCount),
  };
}

render::RectRecord randomRect(SeededRandom& random, render::DisplayList& list)
{
  auto rect = render::RectRecord{
      .shape = randomShape(random),
      .fill =
          render::Fill{.color = randomColor(random), .gradient = std::nullopt},
      .borderWidth = fraction(random) * 4.0F,
      .borderColor = randomColor(random),
      .clip = randomShape(random),
  };
  if (random.between(0, 2) == 0) {
    rect.fill.gradient = randomGradient(random, list);
  }
  return rect;
}

render::ShadowRecord randomShadow(SeededRandom& random)
{
  return render::ShadowRecord{
      .box = randomShape(random).box,
      .radius = 0,
      .offset = render::Point{.x = coordinate(CoordinateSpec{.random = random,
                                                             .low = -4,
                                                             .high = 4}),
                              .y = coordinate(CoordinateSpec{.random = random,
                                                             .low = -4,
                                                             .high = 4})},
      .blur = fraction(random) * 12.0F,
      .spread =
          coordinate(CoordinateSpec{.random = random, .low = -2, .high = 3}),
      .color = randomColor(random),
      .clip = randomShape(random),
  };
}

Case generate(SeededRandom& random)
{
  auto result =
      Case{.list = render::DisplayList{}, .damage = render::PixelRect{}};
  const auto count = static_cast<std::size_t>(random.between(1, 12));
  for (auto index = std::size_t{0}; index < count; ++index) {
    if (random.between(0, 2) == 0) {
      auto shadow = randomShadow(random);
      shadow.radius = 0;
      support::addShadow(result.list, shadow);
    }
    else {
      support::addRect(result.list, randomRect(random, result.list));
    }
  }
  result.damage = render::PixelRect{
      .x = static_cast<std::int32_t>(random.between(-4, 28)),
      .y = static_cast<std::int32_t>(random.between(-4, 28)),
      .width = static_cast<std::int32_t>(random.between(0, 30)),
      .height = static_cast<std::int32_t>(random.between(0, 30)),
  };
  return result;
}

std::optional<std::string> checkPremultiplied(const Case& input)
{
  auto canvas = support::makeCanvas(PROPERTY_SIZE, PROPERTY_SIZE);
  const auto result = support::paintWhole(input.list, canvas);
  if (!result.has_value()) {
    return std::string{"validation rejected a generated display list"};
  }
  for (auto offset = std::size_t{0}; offset < canvas.pixels.size();
       offset += 4) {
    const auto alpha = std::to_integer<unsigned>(canvas.pixels[offset + 3]);
    for (auto channel = std::size_t{0}; channel < 3; ++channel) {
      if (std::to_integer<unsigned>(canvas.pixels[offset + channel]) > alpha) {
        return std::string{
                   "a pixel has a colour channel above its alpha at byte "} +
               std::to_string(offset + channel);
      }
    }
  }
  return std::nullopt;
}

std::optional<std::string> checkDamage(const Case& input)
{
  auto full = support::makeCanvas(PROPERTY_SIZE, PROPERTY_SIZE);
  auto partial = support::makeCanvas(PROPERTY_SIZE, PROPERTY_SIZE);
  const auto before = partial.pixels;
  if (!support::paintWhole(input.list, full).has_value()) {
    return std::string{"validation rejected a generated display list"};
  }
  const auto damage = std::array<render::PixelRect, 1>{input.damage};
  const auto result = render::paint(render::PaintRequest{
      .list = input.list,
      .target = support::targetOf(partial),
      .damage = damage,
  });
  if (!result.has_value()) {
    return std::string{"validation rejected a generated damage rectangle"};
  }
  for (auto y = std::int64_t{0}; std::cmp_less(y, PROPERTY_SIZE); ++y) {
    for (auto x = std::int64_t{0}; std::cmp_less(x, PROPERTY_SIZE); ++x) {
      const auto inside =
          x >= input.damage.x && x < input.damage.x + input.damage.width &&
          y >= input.damage.y && y < input.damage.y + input.damage.height;
      const auto offset = static_cast<std::size_t>(y * PROPERTY_SIZE + x) * 4;
      const auto& expected = inside ? full.pixels : before;
      for (auto channel = std::size_t{0}; channel < 4; ++channel) {
        if (partial.pixels[offset + channel] != expected[offset + channel]) {
          return std::string{"pixel "} + std::to_string(x) + "," +
                 std::to_string(y) +
                 (inside ? " differs from the full paint"
                         : " changed outside the damage");
        }
      }
    }
  }
  return std::nullopt;
}
}

TEST_CASE(
    "every pixel of a random display list keeps its colour below its alpha")
{
  checkProperty(PropertySpec{.name = "render premultiplied output",
                             .seed = PREMULTIPLIED_SEED,
                             .generate = generate,
                             .check = checkPremultiplied});
}

TEST_CASE("a damaged paint matches the full paint inside the damage and leaves "
          "the rest alone")
{
  checkProperty(PropertySpec{.name = "render damage",
                             .seed = DAMAGE_SEED,
                             .generate = generate,
                             .check = checkDamage});
}
