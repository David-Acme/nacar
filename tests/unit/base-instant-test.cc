#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string_view>

namespace
{
constexpr std::int64_t SAMPLE_EPOCH_MS = 1797262200123;
constexpr std::int64_t SAMPLE_UTC_EPOCH_MS = 1797262200000;
}

TEST_CASE("formatInstant writes the Unix epoch as UTC with three digits")
{
  CHECK(nacar::formatInstant(nacar::instantFromEpochMs(0)) ==
        "1970-01-01T00:00:00.000Z");
}

TEST_CASE(
    "formatInstant writes an instant from December 2026 with milliseconds")
{
  CHECK(nacar::formatInstant(nacar::instantFromEpochMs(SAMPLE_EPOCH_MS)) ==
        "2026-12-14T15:30:00.123Z");
}

TEST_CASE("formatInstant writes the last millisecond before the epoch")
{
  CHECK(nacar::formatInstant(nacar::instantFromEpochMs(-1)) ==
        "1969-12-31T23:59:59.999Z");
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

TEST_CASE(
    "formatInstant writes the UTC form of an instant given with an offset")
{
  const auto instant = nacar::parseInstant("2026-12-14T10:30:00.123-05:00");

  REQUIRE(instant.has_value());
  CHECK(nacar::formatInstant(*instant) == "2026-12-14T15:30:00.123Z");
}

TEST_CASE("parseInstant and formatInstant round-trip canonical text")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "1970-01-01T00:00:00.000Z",
               "1969-12-31T23:59:59.999Z", "2026-12-14T15:30:00.123Z",
               "2028-02-29T23:59:59.999Z");

  const auto instant = nacar::parseInstant(text);

  REQUIRE(instant.has_value());
  CHECK(nacar::formatInstant(*instant) == text);
}

TEST_CASE("parseInstant rejects malformed or impossible text")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "", "2026-12-14T15:30:00",
               "2026-12-14T15:30:00.5", "2026-12-14 15:30:00Z",
               "2026-12-14t15:30:00Z", "2026-12-14T15:30:00z",
               " 2026-12-14T15:30:00Z", "2026-12-14T15:30:00Z ",
               "2026-12-14T15:30:00Zjunk", "2026-12-14T15:30:00,5Z",
               "2026-12-14T15:30:00.Z", "2026-12-14T15:30:00.1234567890Z",
               "2026-02-29T00:00:00Z", "2026-13-01T00:00:00Z",
               "2026-12-14T24:00:00Z", "2026-12-14T15:60:00Z",
               "2026-12-14T15:30:60Z", "2026-1a-14T15:30:00Z",
               "2026-12-14T15:30:00+0530", "2026-12-14T15:30:00+05",
               "2026-12-14T15:30:00+05:30:00", "2026-12-14T15:30:00+24:00",
               "2026-12-14T15:30:00+05:60", "2026-12-14T15:30:00*05:30");

  const auto instant = nacar::parseInstant(text);

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_INSTANT));
}
