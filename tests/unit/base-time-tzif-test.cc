#include "base/time/posix-tz.hxx"
#include "base/time/tzif.hxx"
#include "tz-bytes.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <vector>

namespace
{
using nacar::tz_detail::parseTzif;
using nacar::tz_fixture::encodeTzif;
using nacar::tz_fixture::Patch;
using nacar::tz_fixture::TypeSpec;
using nacar::tz_fixture::TzifSpec;
using nacar::tz_fixture::V2_HEADER_OFFSET;

constexpr std::size_t V2 = V2_HEADER_OFFSET;
constexpr std::size_t V2_ISUTC = V2 + 20;
constexpr std::size_t V2_ISSTD = V2 + 24;
constexpr std::size_t V2_LEAP = V2 + 28;
constexpr std::size_t V2_TIMECNT = V2 + 32;
constexpr std::size_t V2_TYPECNT = V2 + 36;
constexpr std::size_t V2_CHARCNT = V2 + 40;
constexpr std::size_t V2_FIRST_TYPE = V2 + 44 + std::size_t{2} * 9;
constexpr std::size_t V1_TYPE_OFFSET = 44;

std::vector<std::uint8_t> validFile()
{
  auto spec = TzifSpec{};
  spec.transitionTimes = {-1000, 1000};
  spec.transitionTypes = {1, 0};
  spec.types =
      {TypeSpec{.utcOffsetSeconds = -18000, .isDst = false, .designation = 0},
       TypeSpec{.utcOffsetSeconds = -14400, .isDst = true, .designation = 4}};
  spec.designations = std::string{"EST\0EDT\0", 8};
  spec.footer = "EST5EDT,M3.2.0,M11.1.0";
  return encodeTzif(spec);
}

std::vector<std::uint8_t> withPatch(std::vector<std::uint8_t> bytes,
                                    const Patch& change)
{
  nacar::tz_fixture::patch(bytes, change);
  return bytes;
}

bool rejects(const std::vector<std::uint8_t>& bytes)
{
  const auto result = parseTzif(bytes);
  return !result && nacar::is(result.error(), nacar::time_errors::INVALID_TZIF);
}

bool rejects(const TzifSpec& spec)
{
  return rejects(encodeTzif(spec));
}

TzifSpec oneTypeSpec(std::int32_t utcOffsetSeconds)
{
  auto spec = TzifSpec{};
  spec.types = {TypeSpec{.utcOffsetSeconds = utcOffsetSeconds,
                         .isDst = false,
                         .designation = 0}};
  return spec;
}
}

TEST_CASE("parseTzif reads the transitions, types and footer of a file")
{
  const auto zone = parseTzif(validFile());

  REQUIRE(zone.has_value());
  CHECK(zone->transitionTimes == std::vector<std::int64_t>{-1000, 1000});
  CHECK(zone->transitionTypes == std::vector<std::uint8_t>{1, 0});
  REQUIRE(zone->types.size() == 2);
  CHECK(zone->types[0].utcOffsetSeconds == -18000);
  CHECK_FALSE(zone->types[0].isDst);
  CHECK(zone->types[1].utcOffsetSeconds == -14400);
  CHECK(zone->types[1].isDst);
  REQUIRE(zone->footer.has_value());
  const auto footer = zone->footer.value_or(nacar::tz_detail::PosixTzRule{});
  CHECK(footer.standardUtcOffsetSeconds == -18000);
  CHECK(footer.dst.value_or(nacar::tz_detail::DstRules{}).dstUtcOffsetSeconds ==
        -14400);
}

TEST_CASE(
    "parseTzif accepts a file without transitions and with an empty footer")
{
  const auto zone = parseTzif(encodeTzif(oneTypeSpec(0)));

  REQUIRE(zone.has_value());
  CHECK(zone->transitionTimes.empty());
  CHECK(zone->transitionTypes.empty());
  CHECK_FALSE(zone->footer.has_value());
}

TEST_CASE("parseTzif accepts version 3 and version 4 files")
{
  for (const auto version : {'3', '4'}) {
    auto spec = TzifSpec{};
    spec.version = static_cast<std::uint8_t>(version);
    CHECK(parseTzif(encodeTzif(spec)).has_value());
  }
}

TEST_CASE("parseTzif skips the contents of the version 1 block")
{
  const auto bytes =
      withPatch(validFile(),
                Patch{.offset = V1_TYPE_OFFSET,
                      .integer = nacar::tz_fixture::i32(
                          std::numeric_limits<std::int32_t>::min())});

  CHECK(parseTzif(bytes).has_value());
}

TEST_CASE("parseTzif skips the indicators of the version 1 block")
{
  auto bytes = validFile();
  bytes.insert(bytes.begin() + static_cast<std::ptrdiff_t>(V2), 2,
               std::uint8_t{0});
  nacar::tz_fixture::patch(bytes, Patch{.offset = 20,
                                        .integer = nacar::tz_fixture::u32(1)});
  nacar::tz_fixture::patch(bytes, Patch{.offset = 24,
                                        .integer = nacar::tz_fixture::u32(1)});
  const auto zone = parseTzif(bytes);

  REQUIRE(zone.has_value());
  CHECK(zone->transitionTimes == std::vector<std::int64_t>{-1000, 1000});
}

TEST_CASE("parseTzif rejects a version 1 file that has no 64-bit data")
{
  auto bytes = validFile();
  bytes.resize(V2_HEADER_OFFSET);
  bytes[4] = 0;

  CHECK(rejects(bytes));
}

TEST_CASE("parseTzif rejects a file whose version byte says version 1")
{
  CHECK(rejects(
      withPatch(validFile(),
                Patch{.offset = 4, .integer = {.value = 0, .width = 1}})));
}

TEST_CASE("parseTzif rejects an unknown version byte")
{
  CHECK(rejects(
      withPatch(validFile(),
                Patch{.offset = 4, .integer = {.value = 'X', .width = 1}})));
}

TEST_CASE("parseTzif rejects a missing or wrong magic number in either block")
{
  CHECK(rejects(
      withPatch(validFile(),
                Patch{.offset = 0, .integer = {.value = 'X', .width = 1}})));
  CHECK(rejects(
      withPatch(validFile(),
                Patch{.offset = V2, .integer = {.value = 'X', .width = 1}})));
}

TEST_CASE("parseTzif rejects every truncation of a valid file")
{
  const auto bytes = validFile();

  for (auto length = std::size_t{0}; length < bytes.size(); ++length) {
    auto truncated = bytes;
    truncated.resize(length);
    CAPTURE(length);
    CHECK(rejects(truncated));
  }
}

TEST_CASE("parseTzif rejects counts that make a block larger than the file")
{
  const auto huge = nacar::tz_fixture::u32(0xFFFFFFFF);

  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_TIMECNT, .integer = huge})));
  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_TYPECNT, .integer = huge})));
  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_CHARCNT, .integer = huge})));
  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_LEAP, .integer = huge})));
  CHECK(rejects(withPatch(validFile(), Patch{.offset = 32, .integer = huge})));
}

TEST_CASE("parseTzif rejects a zero type count or a zero designation count")
{
  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_TYPECNT,
                                   .integer = nacar::tz_fixture::u32(0)})));
  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_CHARCNT,
                                   .integer = nacar::tz_fixture::u32(0)})));
  CHECK(rejects(
      withPatch(validFile(),
                Patch{.offset = 36, .integer = nacar::tz_fixture::u32(0)})));
  auto noTypes = TzifSpec{};
  noTypes.types = {};
  noTypes.footer = "UTC0";
  CHECK(rejects(noTypes));
}

TEST_CASE(
    "parseTzif accepts isutcnt and isstdcnt of zero or the type count only")
{
  auto both = TzifSpec{};
  both.types =
      {TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 0},
       TypeSpec{.utcOffsetSeconds = 3600, .isDst = true, .designation = 0}};
  both.standardIndicators = {1, 0};
  both.utcIndicators = {0, 1};
  CHECK(parseTzif(encodeTzif(both)).has_value());

  auto standardOnly = both;
  standardOnly.utcIndicators.clear();
  CHECK(parseTzif(encodeTzif(standardOnly)).has_value());

  auto oneIndicator = both;
  oneIndicator.utcIndicators = {1};
  CHECK(rejects(oneIndicator));
  CHECK(rejects(withPatch(encodeTzif(both),
                          Patch{.offset = V2_ISUTC,
                                .integer = nacar::tz_fixture::u32(1)})));
  CHECK(rejects(withPatch(encodeTzif(both),
                          Patch{.offset = V2_ISSTD,
                                .integer = nacar::tz_fixture::u32(1)})));
}

TEST_CASE("parseTzif rejects transition times that are not strictly ascending")
{
  auto spec = TzifSpec{};
  spec.transitionTimes = {1000, 1000};
  spec.transitionTypes = {0, 0};
  CHECK(rejects(spec));
  spec.transitionTimes = {1000, 999};
  CHECK(rejects(spec));
}

TEST_CASE("parseTzif rejects a transition type index that is out of range")
{
  auto spec = TzifSpec{};
  spec.transitionTimes = {0, 1};
  spec.transitionTypes = {2, 0};
  spec.types =
      {TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 0},
       TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 0}};
  CHECK(rejects(spec));
}

TEST_CASE("parseTzif accepts UTC offsets at the RFC 9636 limits and rejects "
          "offsets beyond them")
{
  CHECK(parseTzif(encodeTzif(oneTypeSpec(-89999))).has_value());
  CHECK(parseTzif(encodeTzif(oneTypeSpec(93599))).has_value());
  CHECK(rejects(oneTypeSpec(-90000)));
  CHECK(rejects(oneTypeSpec(93600)));
  CHECK(rejects(oneTypeSpec(std::numeric_limits<std::int32_t>::min())));
  CHECK(rejects(oneTypeSpec(std::numeric_limits<std::int32_t>::max())));
}

TEST_CASE("parseTzif rejects an isdst value other than 0 or 1")
{
  CHECK(rejects(
      withPatch(validFile(), Patch{.offset = V2_FIRST_TYPE + 4,
                                   .integer = {.value = 2, .width = 1}})));
}

TEST_CASE("parseTzif rejects a designation index with no NUL at or after it")
{
  auto noNul = TzifSpec{};
  noNul.types = {
      TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 4}};
  noNul.designations = std::string{"EST\0EDT", 7};
  CHECK(rejects(noNul));

  auto outOfRange = TzifSpec{};
  outOfRange.types = {
      TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 4}};
  outOfRange.designations = std::string{"UTC\0", 4};
  CHECK(rejects(outOfRange));
}

TEST_CASE(
    "parseTzif accepts a designation index that points at the terminating NUL")
{
  auto spec = TzifSpec{};
  spec.types = {
      TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 3}};
  spec.designations = std::string{"UTC\0", 4};

  CHECK(parseTzif(encodeTzif(spec)).has_value());
}

TEST_CASE("parseTzif rejects designations without any NUL terminator")
{
  auto spec = TzifSpec{};
  spec.types = {
      TypeSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 0}};
  spec.designations = std::string{"UTC"};
  CHECK(rejects(spec));
}

TEST_CASE("parseTzif rejects leap second records, as the right/ zones have")
{
  auto spec = TzifSpec{};
  spec.leapTimes = {5};
  CHECK(rejects(spec));
  spec.leapTimes = {5, 6};
  CHECK(rejects(spec));
  spec.leapTimes = {5, 5};
  CHECK(rejects(spec));
}

TEST_CASE("parseTzif rejects a footer that is missing")
{
  auto bytes = validFile();
  const auto leading =
      bytes.size() - std::string{"EST5EDT,M3.2.0,M11.1.0"}.size() - 2;
  bytes[leading] = 'X';

  CHECK(rejects(bytes));
}

TEST_CASE("parseTzif rejects a footer that is not terminated by a newline")
{
  auto bytes = validFile();
  bytes.pop_back();

  CHECK(rejects(bytes));
}

TEST_CASE("parseTzif rejects bytes after the footer")
{
  auto bytes = validFile();
  bytes.push_back('X');

  CHECK(rejects(bytes));
}

TEST_CASE("parseTzif reports a footer that is not a POSIX TZ rule")
{
  auto spec = oneTypeSpec(0);
  spec.footer = "garbage";
  const auto zone = parseTzif(encodeTzif(spec));

  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::INVALID_TZ_RULE));
  spec.footer = "A";
  const auto single = parseTzif(encodeTzif(spec));
  REQUIRE_FALSE(single.has_value());
  CHECK(nacar::is(single.error(), nacar::time_errors::INVALID_TZ_RULE));
}

TEST_CASE(
    "parseTzif accepts a footer offset up to 24:59:59 and rejects 25 hours")
{
  auto spec = oneTypeSpec(0);
  spec.footer = "XYZ-24:59:59";
  CHECK(parseTzif(encodeTzif(spec)).has_value());
  spec.footer = "XYZ-25";
  const auto zone = parseTzif(encodeTzif(spec));
  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::INVALID_TZ_RULE));
}

TEST_CASE("parseTzif rejects an empty input")
{
  CHECK(rejects(std::vector<std::uint8_t>{}));
}
