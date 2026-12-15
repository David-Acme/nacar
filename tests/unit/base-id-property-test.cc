#include "property-generators.hxx"
#include "property.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/manual-clock.hxx>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;
using nacar::test_support::randomVersion7Bytes;

constexpr auto ROUND_TRIP_SEED = std::uint64_t{20261331};
constexpr auto ORDER_SEED = std::uint64_t{20261332};
constexpr auto MAX_CLOCK_START_MS =
    static_cast<std::int64_t>(std::uint64_t{1} << 40U);
constexpr auto MAX_IDS = std::size_t{24};
constexpr auto HYPHEN_POSITIONS = std::to_array<std::size_t>({8, 13, 18, 23});
constexpr auto TEXT_LENGTH = std::size_t{36};

struct RoundTripCase
{
  nacar::Uuid7::Bytes bytes;
};

std::int64_t timestampOf(const nacar::Uuid7::Bytes& bytes)
{
  auto value = std::uint64_t{0};
  for (auto index = std::size_t{0}; index < 6; ++index) {
    value = (value << 8U) | static_cast<std::uint64_t>(bytes.at(index));
  }
  return static_cast<std::int64_t>(value);
}

std::optional<std::string> checkRoundTrip(const RoundTripCase& input)
{
  const auto id = nacar::Uuid7::fromBytes(input.bytes);
  if (!id.has_value()) {
    return "fromBytes must accept a version 7 id with the RFC variant";
  }
  const auto text = id->toString();
  if (text.size() != TEXT_LENGTH) {
    return "toString must write 36 characters, got " +
           std::to_string(text.size());
  }
  for (const auto position : HYPHEN_POSITIONS) {
    if (text[position] != '-') {
      return "toString must put a hyphen at position " +
             std::to_string(position) + " of " + text;
    }
  }
  const auto parsed = nacar::Uuid7::parse(text);
  if (!parsed.has_value() || *parsed != *id) {
    return "parse(format(id)) must be the id for " + text;
  }
  auto upper = text;
  std::ranges::transform(upper, upper.begin(), [](char character) {
    return character >= 'a' && character <= 'f'
               ? static_cast<char>(character - 'a' + 'A')
               : character;
  });
  const auto fromUpper = nacar::Uuid7::parse(upper);
  if (!fromUpper.has_value() || *fromUpper != *id) {
    return "parse must read upper case hexadecimal as the same id: " + upper;
  }
  if (nacar::epochMs(id->timestamp()) != timestampOf(input.bytes)) {
    return "timestamp must read the 48 bit millisecond field of " + text;
  }
  return std::nullopt;
}

struct ClockCase
{
  std::int64_t start = 0;
  std::vector<std::int64_t> steps;
};

std::int64_t randomStep(Random& random)
{
  const auto roll = random.below(8);
  if (roll < 3) {
    return 0;
  }
  if (roll < 6) {
    return static_cast<std::int64_t>(random.below(5));
  }
  return static_cast<std::int64_t>(random.below(3600000));
}

ClockCase randomClock(Random& random)
{
  auto steps = std::vector<std::int64_t>{};
  const auto count = 2 + random.below(MAX_IDS);
  for (auto index = std::size_t{0}; index < count; ++index) {
    steps.push_back(randomStep(random));
  }
  return ClockCase{.start = random.between(0, MAX_CLOCK_START_MS),
                   .steps = std::move(steps)};
}

std::optional<std::string> checkOrder(const ClockCase& input)
{
  auto clock = nacar::test::ManualClock{nacar::instantFromEpochMs(input.start)};
  auto ids = std::vector<nacar::Uuid7>{};
  for (const auto step : input.steps) {
    ids.push_back(nacar::Uuid7::generate(clock));
    clock.advance(nacar::Duration{step});
  }
  for (auto index = std::size_t{1}; index < ids.size(); ++index) {
    if (!(ids[index - 1] < ids[index])) {
      return "ids from a moving clock must sort in creation order: id " +
             std::to_string(index - 1) + " " + ids[index - 1].toString() +
             " is not before id " + std::to_string(index) + " " +
             ids[index].toString();
    }
  }
  return std::nullopt;
}
}

TEST_CASE("Uuid7 parse reads back every formatted id in lower and upper case")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "uuid7 round trip",
                   .seed = ROUND_TRIP_SEED,
                   .generate =
                       [](Random& random) {
                         return RoundTripCase{.bytes =
                                                  randomVersion7Bytes(random)};
                       },
                   .check = checkRoundTrip});
}

TEST_CASE("Uuid7 ids from a ManualClock that moves forward sort in creation "
          "order")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "uuid7 creation order",
                   .seed = ORDER_SEED,
                   .generate = randomClock,
                   .check = checkOrder});
}
