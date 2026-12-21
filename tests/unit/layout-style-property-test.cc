#include "property.hxx"

#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace
{
using nacar::Align;
using nacar::Direction;
using nacar::Display;
using nacar::Edges;
using nacar::FlexDirection;
using nacar::Gap;
using nacar::Justify;
using nacar::LayoutTree;
using nacar::Length;
using nacar::LengthUnit;
using nacar::Overflow;
using nacar::PositionType;
using nacar::Style;
using nacar::Wrap;
using nacar::test_support::PropertySpec;
using Random = nacar::test::SeededRandom;

constexpr auto STYLE_ROUND_TRIP_SEED = std::uint64_t{20261215};

constexpr auto DISPLAYS =
    std::to_array<Display>({Display::flex, Display::none});
constexpr auto POSITION_TYPES = std::to_array<PositionType>(
    {PositionType::relative, PositionType::absolute});
constexpr auto FLEX_DIRECTIONS = std::to_array<FlexDirection>(
    {FlexDirection::column, FlexDirection::columnReverse, FlexDirection::row,
     FlexDirection::rowReverse});
constexpr auto WRAPS =
    std::to_array<Wrap>({Wrap::noWrap, Wrap::wrap, Wrap::wrapReverse});
constexpr auto JUSTIFIES = std::to_array<Justify>(
    {Justify::flexStart, Justify::center, Justify::flexEnd,
     Justify::spaceBetween, Justify::spaceAround, Justify::spaceEvenly});
constexpr auto ITEM_ALIGNS =
    std::to_array<Align>({Align::flexStart, Align::center, Align::flexEnd,
                          Align::stretch, Align::baseline});
constexpr auto SELF_ALIGNS =
    std::to_array<Align>({Align::automatic, Align::flexStart, Align::center,
                          Align::flexEnd, Align::stretch, Align::baseline});
constexpr auto CONTENT_ALIGNS = std::to_array<Align>(
    {Align::flexStart, Align::center, Align::flexEnd, Align::stretch,
     Align::spaceBetween, Align::spaceAround, Align::spaceEvenly});
constexpr auto OVERFLOWS = std::to_array<Overflow>(
    {Overflow::visible, Overflow::hidden, Overflow::scroll});
constexpr auto DIRECTIONS = std::to_array<Direction>(
    {Direction::inherit, Direction::ltr, Direction::rtl});
constexpr auto SCALAR_EDGES =
    std::to_array<float>({0.0F, 1.0F, 0.5F, 10.3F, 100.0F, 16777216.0F, 1e-38F,
                          1e-45F, 3.4028235e38F, -1.0F, -0.5F, -3.4028235e38F});

template <typename Value, std::size_t COUNT>
Value pick(Random& random, const std::array<Value, COUNT>& values)
{
  return values.at(random.below(COUNT));
}

float randomScalar(Random& random, bool allowNegative)
{
  const auto raw =
      random.below(2) == 0
          ? SCALAR_EDGES.at(random.below(SCALAR_EDGES.size()))
          : std::bit_cast<float>(static_cast<std::uint32_t>(random.next()));
  const auto finite = std::isfinite(raw) ? raw : 0.0F;
  return allowNegative ? finite : std::fabs(finite);
}

struct RandomLengthSpec
{
  Random& random;
  bool allowAutomatic;
  bool allowNegative;
};

Length randomLength(RandomLengthSpec spec)
{
  const auto kind = spec.random.below(spec.allowAutomatic ? 3 : 2);
  if (kind == 2) {
    return Length{.unit = LengthUnit::automatic, .value = 0.0F};
  }
  return Length{.unit = kind == 0 ? LengthUnit::points : LengthUnit::percent,
                .value = randomScalar(spec.random, spec.allowNegative)};
}

struct RandomOptionalLengthSpec
{
  Random& random;
  bool allowAutomatic;
  bool allowNegative;
};

std::optional<Length> randomOptionalLength(RandomOptionalLengthSpec spec)
{
  if (spec.random.below(2) == 0) {
    return std::nullopt;
  }
  return randomLength(RandomLengthSpec{.random = spec.random,
                                       .allowAutomatic = spec.allowAutomatic,
                                       .allowNegative = spec.allowNegative});
}

struct RandomLengthEdgesSpec
{
  Random& random;
  bool allowAutomatic;
  bool allowNegative;
};

Edges<Length> randomLengthEdges(RandomLengthEdgesSpec spec)
{
  return Edges<Length>{
      .left =
          randomLength(RandomLengthSpec{.random = spec.random,
                                        .allowAutomatic = spec.allowAutomatic,
                                        .allowNegative = spec.allowNegative}),
      .top =
          randomLength(RandomLengthSpec{.random = spec.random,
                                        .allowAutomatic = spec.allowAutomatic,
                                        .allowNegative = spec.allowNegative}),
      .right =
          randomLength(RandomLengthSpec{.random = spec.random,
                                        .allowAutomatic = spec.allowAutomatic,
                                        .allowNegative = spec.allowNegative}),
      .bottom =
          randomLength(RandomLengthSpec{.random = spec.random,
                                        .allowAutomatic = spec.allowAutomatic,
                                        .allowNegative = spec.allowNegative}),
      .start = randomOptionalLength(
          RandomOptionalLengthSpec{.random = spec.random,
                                   .allowAutomatic = spec.allowAutomatic,
                                   .allowNegative = spec.allowNegative}),
      .end = randomOptionalLength(
          RandomOptionalLengthSpec{.random = spec.random,
                                   .allowAutomatic = spec.allowAutomatic,
                                   .allowNegative = spec.allowNegative})};
}

Edges<float> randomBorder(Random& random)
{
  const auto optionalWidth = [&random]() -> std::optional<float> {
    if (random.below(2) == 0) {
      return std::nullopt;
    }
    return randomScalar(random, false);
  };
  return Edges<float>{.left = randomScalar(random, false),
                      .top = randomScalar(random, false),
                      .right = randomScalar(random, false),
                      .bottom = randomScalar(random, false),
                      .start = optionalWidth(),
                      .end = optionalWidth()};
}

std::optional<float> randomAspectRatio(Random& random)
{
  if (random.below(2) == 0) {
    return std::nullopt;
  }
  const auto ratio = randomScalar(random, false);
  return ratio > 0.0F ? ratio : 1.0F;
}

Style randomStyle(Random& random)
{
  return Style{
      .display = pick(random, DISPLAYS),
      .positionType = pick(random, POSITION_TYPES),
      .inset = randomLengthEdges(RandomLengthEdgesSpec{.random = random,
                                                       .allowAutomatic = true,
                                                       .allowNegative = true}),
      .flexDirection = pick(random, FLEX_DIRECTIONS),
      .wrap = pick(random, WRAPS),
      .justifyContent = pick(random, JUSTIFIES),
      .alignItems = pick(random, ITEM_ALIGNS),
      .alignSelf = pick(random, SELF_ALIGNS),
      .alignContent = pick(random, CONTENT_ALIGNS),
      .flexGrow = randomScalar(random, false),
      .flexShrink = randomScalar(random, false),
      .flexBasis = randomLength(RandomLengthSpec{.random = random,
                                                 .allowAutomatic = true,
                                                 .allowNegative = false}),
      .width = randomLength(RandomLengthSpec{.random = random,
                                             .allowAutomatic = true,
                                             .allowNegative = false}),
      .height = randomLength(RandomLengthSpec{.random = random,
                                              .allowAutomatic = true,
                                              .allowNegative = false}),
      .minWidth = randomLength(RandomLengthSpec{.random = random,
                                                .allowAutomatic = true,
                                                .allowNegative = false}),
      .minHeight = randomLength(RandomLengthSpec{.random = random,
                                                 .allowAutomatic = true,
                                                 .allowNegative = false}),
      .maxWidth = randomLength(RandomLengthSpec{.random = random,
                                                .allowAutomatic = true,
                                                .allowNegative = false}),
      .maxHeight = randomLength(RandomLengthSpec{.random = random,
                                                 .allowAutomatic = true,
                                                 .allowNegative = false}),
      .aspectRatio = randomAspectRatio(random),
      .padding =
          randomLengthEdges(RandomLengthEdgesSpec{.random = random,
                                                  .allowAutomatic = false,
                                                  .allowNegative = false}),
      .border = randomBorder(random),
      .gap =
          Gap{.row = randomLength(RandomLengthSpec{.random = random,
                                                   .allowAutomatic = false,
                                                   .allowNegative = false}),
              .column = randomLength(RandomLengthSpec{.random = random,
                                                      .allowAutomatic = false,
                                                      .allowNegative = false})},
      .overflow = pick(random, OVERFLOWS),
      .direction = pick(random, DIRECTIONS)};
}

bool sameLength(const Length& expected, const Length& actual)
{
  return expected.unit == actual.unit && expected.value == actual.value;
}

bool sameOptionalLength(const std::optional<Length>& expected,
                        const std::optional<Length>& actual)
{
  if (!expected.has_value() || !actual.has_value()) {
    return expected.has_value() == actual.has_value();
  }
  return sameLength(*expected, *actual);
}

bool sameLengthEdges(const Edges<Length>& expected, const Edges<Length>& actual)
{
  return sameLength(expected.left, actual.left) &&
         sameLength(expected.top, actual.top) &&
         sameLength(expected.right, actual.right) &&
         sameLength(expected.bottom, actual.bottom) &&
         sameOptionalLength(expected.start, actual.start) &&
         sameOptionalLength(expected.end, actual.end);
}

bool sameBorder(const Edges<float>& expected, const Edges<float>& actual)
{
  return expected.left == actual.left && expected.top == actual.top &&
         expected.right == actual.right && expected.bottom == actual.bottom &&
         expected.start == actual.start && expected.end == actual.end;
}

std::optional<std::string> firstDifference(const Style& expected,
                                           const Style& actual)
{
  const auto checks = std::to_array<std::pair<std::string_view, bool>>(
      {{"display", expected.display != actual.display},
       {"positionType", expected.positionType != actual.positionType},
       {"inset", !sameLengthEdges(expected.inset, actual.inset)},
       {"flexDirection", expected.flexDirection != actual.flexDirection},
       {"wrap", expected.wrap != actual.wrap},
       {"justifyContent", expected.justifyContent != actual.justifyContent},
       {"alignItems", expected.alignItems != actual.alignItems},
       {"alignSelf", expected.alignSelf != actual.alignSelf},
       {"alignContent", expected.alignContent != actual.alignContent},
       {"flexGrow", expected.flexGrow != actual.flexGrow},
       {"flexShrink", expected.flexShrink != actual.flexShrink},
       {"flexBasis", !sameLength(expected.flexBasis, actual.flexBasis)},
       {"width", !sameLength(expected.width, actual.width)},
       {"height", !sameLength(expected.height, actual.height)},
       {"minWidth", !sameLength(expected.minWidth, actual.minWidth)},
       {"minHeight", !sameLength(expected.minHeight, actual.minHeight)},
       {"maxWidth", !sameLength(expected.maxWidth, actual.maxWidth)},
       {"maxHeight", !sameLength(expected.maxHeight, actual.maxHeight)},
       {"aspectRatio", expected.aspectRatio != actual.aspectRatio},
       {"padding", !sameLengthEdges(expected.padding, actual.padding)},
       {"border", !sameBorder(expected.border, actual.border)},
       {"gap.row", !sameLength(expected.gap.row, actual.gap.row)},
       {"gap.column", !sameLength(expected.gap.column, actual.gap.column)},
       {"overflow", expected.overflow != actual.overflow},
       {"direction", expected.direction != actual.direction}});
  const auto found = std::ranges::find_if(checks, [](const auto& check) {
    return check.second;
  });
  if (found == checks.end()) {
    return std::nullopt;
  }
  return std::string{found->first};
}

std::optional<std::string> checkRoundTrip(const Style& input)
{
  auto tree = LayoutTree{};
  const auto node = tree.createNode();
  if (!tree.setStyle(node, input).has_value()) {
    return "setStyle rejected a style the generator makes valid";
  }
  const auto read = tree.style(node);
  if (!read.has_value()) {
    return "style() failed for a node that setStyle accepted";
  }
  const auto difference = firstDifference(input, *read);
  if (difference.has_value()) {
    return "style() differs from the stored style in field " + *difference;
  }
  return std::nullopt;
}
}

TEST_CASE("style() returns every valid style field by field after setStyle",
          "[layout][style][property]")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "layout style round trip",
                   .seed = STYLE_ROUND_TRIP_SEED,
                   .generate =
                       [](Random& random) { return randomStyle(random); },
                   .check = checkRoundTrip});
}

TEST_CASE("a new node reads back the default style", "[layout][style]")
{
  auto tree = LayoutTree{};
  const auto node = tree.createNode();
  const auto read = tree.style(node);
  REQUIRE(read.has_value());
  CHECK_FALSE(firstDifference(Style{}, *read).has_value());
}
