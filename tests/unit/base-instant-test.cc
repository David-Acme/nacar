#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr std::int64_t SAMPLE_EPOCH_MS = 1797262200123;
constexpr std::int64_t SAMPLE_UTC_EPOCH_MS = 1797262200000;
constexpr std::int64_t FIRST_SUPPORTED_MS = -62167219200000;
constexpr std::int64_t LAST_SUPPORTED_MS = 253402300799999;

std::string formatted(nacar::Instant instant)
{
  const auto text = nacar::formatInstant(instant);
  REQUIRE(text.has_value());
  return *text;
}
}

TEST_CASE("formatInstant writes the Unix epoch as UTC with three digits")
{
  CHECK(formatted(nacar::instantFromEpochMs(0)) == "1970-01-01T00:00:00.000Z");
}

TEST_CASE(
    "formatInstant writes an instant from December 2026 with milliseconds")
{
  CHECK(formatted(nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)) ==
        "2026-12-14T15:30:00.123Z");
}

TEST_CASE("formatInstant writes the last millisecond before the epoch")
{
  CHECK(formatted(nacar::instantFromEpochMs(-1)) == "1969-12-31T23:59:59.999Z");
}

TEST_CASE("formatInstant writes the first and last supported instants")
{
  CHECK(formatted(nacar::instantFromEpochMs(FIRST_SUPPORTED_MS)) ==
        "0000-01-01T00:00:00.000Z");
  CHECK(formatted(nacar::instantFromEpochMs(LAST_SUPPORTED_MS)) ==
        "9999-12-31T23:59:59.999Z");
}

TEST_CASE("formatInstant rejects instants outside the years 0000 to 9999")
{
  const auto epoch =
      GENERATE(as<std::int64_t>{}, FIRST_SUPPORTED_MS - 1,
               LAST_SUPPORTED_MS + 1, std::numeric_limits<std::int64_t>::min(),
               std::numeric_limits<std::int64_t>::max());

  const auto text = nacar::formatInstant(nacar::instantFromEpochMs(epoch));

  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE("parseInstant accepts the Z zone")
{
  const auto instant = nacar::parseInstant("2026-12-14T15:30:00.123Z");

  REQUIRE(instant.has_value());
  CHECK(nacar::epochMs(*instant) == SAMPLE_EPOCH_MS);
}

TEST_CASE(
    "parseInstant reads negative and positive offsets as the same instant")
{
  const auto utc = nacar::parseInstant("2026-12-14T15:30:00Z");
  const auto west = nacar::parseInstant("2026-12-14T10:30:00-05:00");
  const auto east = nacar::parseInstant("2026-12-14T21:00:00+05:30");

  REQUIRE(utc.has_value());
  REQUIRE(west.has_value());
  REQUIRE(east.has_value());
  CHECK(nacar::epochMs(*west) == nacar::epochMs(*utc));
  CHECK(nacar::epochMs(*east) == nacar::epochMs(*utc));
}

TEST_CASE("parseInstant accepts the largest offset of 23 hours 59 minutes")
{
  CHECK(nacar::parseInstant("2026-12-14T15:30:00+23:59").has_value());
  CHECK(nacar::parseInstant("2026-12-14T15:30:00-23:59").has_value());
}

TEST_CASE("parseInstant reads one fraction digit as tenths of a second")
{
  const auto instant = nacar::parseInstant("2026-12-14T15:30:00.5Z");

  REQUIRE(instant.has_value());
  CHECK(nacar::epochMs(*instant) == SAMPLE_UTC_EPOCH_MS + 500);
}

TEST_CASE("parseInstant truncates fraction digits beyond milliseconds")
{
  const auto instant = nacar::parseInstant("2026-12-14T15:30:00.123456789Z");

  REQUIRE(instant.has_value());
  CHECK(nacar::epochMs(*instant) == SAMPLE_EPOCH_MS);
}

TEST_CASE("parseInstant accepts a leap day")
{
  CHECK(nacar::parseInstant("2028-02-29T00:00:00Z").has_value());
}

TEST_CASE("parseInstant accepts the first and last supported instants")
{
  const auto first = nacar::parseInstant("0000-01-01T00:00:00Z");
  const auto last = nacar::parseInstant("9999-12-31T23:59:59.999Z");

  REQUIRE(first.has_value());
  REQUIRE(last.has_value());
  CHECK(nacar::epochMs(*first) == FIRST_SUPPORTED_MS);
  CHECK(nacar::epochMs(*last) == LAST_SUPPORTED_MS);
}

TEST_CASE("parseInstant rejects an offset that moves the instant out of range")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "9999-12-31T23:59:59-01:00",
               "0000-01-01T00:00:00+01:00");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE(
    "formatInstant writes the UTC form of an instant given with an offset")
{
  const auto instant = nacar::parseInstant("2026-12-14T10:30:00.123-05:00");

  REQUIRE(instant.has_value());
  CHECK(formatted(*instant) == "2026-12-14T15:30:00.123Z");
}

TEST_CASE("parseInstant and formatInstant round-trip canonical text")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "0000-01-01T00:00:00.000Z",
               "1970-01-01T00:00:00.000Z", "1969-12-31T23:59:59.999Z",
               "2026-12-14T15:30:00.123Z", "2028-02-29T23:59:59.999Z",
               "9999-12-31T23:59:59.999Z");

  const auto instant = nacar::parseInstant(text);

  REQUIRE(instant.has_value());
  CHECK(formatted(*instant) == text);
}

TEST_CASE("parseInstant rejects a wrong separator in any position")
{
  const auto text = GENERATE(as<std::string_view>{}, "2026/12-14T15:30:00Z",
                             "2026-12/14T15:30:00Z", "2026-12-14 15:30:00Z",
                             "2026-12-14T15-30:00Z", "2026-12-14T15:30-00Z");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}

TEST_CASE("parseInstant accepts lower case t and z as RFC 3339 allows")
{
  const auto lower = nacar::parseInstant("2026-12-14t15:30:00z");
  const auto upper = nacar::parseInstant("2026-12-14T15:30:00Z");

  REQUIRE(lower.has_value());
  REQUIRE(upper.has_value());
  CHECK(nacar::epochMs(*lower) == nacar::epochMs(*upper));
}

TEST_CASE("parseInstant accepts a lower case t with a fraction and an offset")
{
  const auto lower = nacar::parseInstant("2026-12-14t15:30:00.5+01:00");
  const auto upper = nacar::parseInstant("2026-12-14T14:30:00.500Z");

  REQUIRE(lower.has_value());
  REQUIRE(upper.has_value());
  CHECK(nacar::epochMs(*lower) == nacar::epochMs(*upper));
}

TEST_CASE("parseInstant rejects any offset sign other than plus or minus")
{
  const auto sign = GENERATE(as<char>{}, '~', 'x', ' ', '0', '\0');
  auto text = std::string{"2026-12-14T15:30:00+05:30"};
  text[19] = sign;

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}

TEST_CASE(
    "parseInstant rejects a non-digit inside any date, time or fraction field")
{
  const auto text = GENERATE(as<std::string_view>{}, "20x6-12-14T15:30:00Z",
                             "2026-1x-14T15:30:00Z", "2026-12-1 T15:30:00Z",
                             "2026-12-14Tx5:30:00Z", "2026-12-14T15:3x:00Z",
                             "2026-12-14T15:30:0xZ", "2026-12-14T15:30:00.1xZ");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}

TEST_CASE("parseInstant rejects a non-digit in the offset hours or minutes")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "2026-12-14T15:30:00+0x:30",
               "2026-12-14T15:30:00+05:3x");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}

TEST_CASE("parseInstant rejects an offset with an invalid sign or separator")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "2026-12-14T15:30:00*05:30",
               "2026-12-14T15:30:00+05 30");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}

TEST_CASE("parseInstant rejects malformed or impossible text")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "", "2026-12-14T15:30:0",
               "2026-12-14T15:30:00", "2026-12-14T15:30:00.5",
               "2026-12-14 15:30:00Z", " 2026-12-14T15:30:00Z",
               "2026-12-14T15:30:00Z ", "2026-12-14T15:30:00Zjunk",
               "2026-12-14T15:30:00,5Z", "2026-12-14T15:30:00.Z",
               "2026-12-14T15:30:00.1234567890Z", "2026-02-29T00:00:00Z",
               "2026-13-01T00:00:00Z", "2026-12-14T24:00:00Z",
               "2026-12-14T15:60:00Z", "2026-12-14T15:30:60Z",
               "2026-12-14T15:30:00+0530", "2026-12-14T15:30:00+05",
               "2026-12-14T15:30:00+05:30:00", "2026-12-14T15:30:00+24:00",
               "2026-12-14T15:30:00+05:60");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}
