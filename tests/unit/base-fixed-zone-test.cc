#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <string_view>

using namespace std::chrono_literals;

namespace
{
constexpr std::int64_t FIRST_SUPPORTED_MS = -62167219200000;
constexpr std::int64_t LAST_SUPPORTED_MS = 253402300799999;

nacar::Instant instantOf(std::string_view text)
{
  const auto instant = nacar::parseInstant(text);
  REQUIRE(instant.has_value());
  return *instant;
}

nacar::CivilTime civilTime(int hour, int minute)
{
  return nacar::CivilTime{std::chrono::minutes{hour * 60 + minute}};
}
}

TEST_CASE("FixedZone is named UTC when the offset is zero")
{
  CHECK(nacar::test::FixedZone{std::chrono::minutes{0}}.name() == "UTC");
}

TEST_CASE(
    "FixedZone names a non-zero offset with its sign and hours and minutes")
{
  CHECK(nacar::test::FixedZone{std::chrono::minutes{330}}.name() ==
        "UTC+05:30");
  CHECK(nacar::test::FixedZone{std::chrono::minutes{-300}}.name() ==
        "UTC-05:00");
  CHECK(nacar::test::FixedZone{std::chrono::minutes{-30}}.name() ==
        "UTC-00:30");
  CHECK(nacar::test::FixedZone{std::chrono::minutes{1439}}.name() ==
        "UTC+23:59");
}

TEST_CASE("FixedZone clamps an offset beyond 23 hours 59 minutes")
{
  const auto largest = nacar::test::FixedZone{std::chrono::minutes::max()};
  const auto smallest = nacar::test::FixedZone{std::chrono::minutes::min()};

  CHECK(largest.name() == "UTC+23:59");
  CHECK(largest.offsetAt(instantOf("2026-12-14T15:30:00Z")) ==
        std::chrono::minutes{1439});
  CHECK(smallest.name() == "UTC-23:59");
  CHECK(smallest.offsetAt(instantOf("2026-12-14T15:30:00Z")) ==
        std::chrono::minutes{-1439});
}

TEST_CASE("FixedZone offsetAt returns the configured offset at any instant")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{-300}};

  CHECK(zone.offsetAt(instantOf("2026-07-01T00:00:00Z")) ==
        std::chrono::minutes{-300});
  CHECK(zone.offsetAt(instantOf("1969-12-31T23:59:59.999Z")) ==
        std::chrono::minutes{-300});
  CHECK(zone.offsetAt(nacar::instantFromEpochMs(
            std::numeric_limits<std::int64_t>::max())) ==
        std::chrono::minutes{-300});
}

TEST_CASE("FixedZone startOfDay is midnight shifted by the offset")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{-300}};

  const auto start = zone.startOfDay(2026y / 12 / 14);

  REQUIRE(start.has_value());
  CHECK(*start == instantOf("2026-12-14T05:00:00Z"));
}

TEST_CASE("FixedZone startOfDay accepts the first and last supported day")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{0}};

  const auto first = zone.startOfDay(0y / 1 / 1);
  const auto last = zone.startOfDay(9999y / 12 / 31);

  REQUIRE(first.has_value());
  REQUIRE(last.has_value());
  CHECK(nacar::epochMs(*first) == FIRST_SUPPORTED_MS);
  CHECK(nacar::epochMs(*last) == 253402214400000);
}

TEST_CASE("FixedZone toInstant subtracts the offset from the local time")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{330}};

  const auto instant = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 12 / 14,
                            .time = civilTime(9, 15),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE(instant.has_value());
  CHECK(*instant == instantOf("2026-12-14T03:45:00Z"));
}

TEST_CASE("FixedZone toInstant never reports a gap or a repeated time")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{-300}};

  const auto gap = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 3 / 8,
                            .time = civilTime(2, 30),
                            .ambiguity = nacar::Ambiguity::reject});
  const auto repeated = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(1, 30),
                            .ambiguity = nacar::Ambiguity::reject});

  REQUIRE(gap.has_value());
  REQUIRE(repeated.has_value());
  CHECK(*gap == instantOf("2026-03-08T07:30:00Z"));
  CHECK(*repeated == instantOf("2026-11-01T06:30:00Z"));
}

TEST_CASE(
    "FixedZone toInstant accepts the first and last minute of a supported day")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{0}};

  const auto first = zone.toInstant(
      nacar::ToInstantInput{.date = 0y / 1 / 1,
                            .time = civilTime(0, 0),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto last = zone.toInstant(
      nacar::ToInstantInput{.date = 9999y / 12 / 31,
                            .time = civilTime(23, 59),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE(first.has_value());
  REQUIRE(last.has_value());
  CHECK(nacar::epochMs(*first) == FIRST_SUPPORTED_MS);
  CHECK(nacar::epochMs(*last) == LAST_SUPPORTED_MS - 59999);
}

TEST_CASE("FixedZone toInstant rejects an instant outside 0000 to 9999 UTC")
{
  const auto west = nacar::test::FixedZone{std::chrono::minutes{-1}};
  const auto east = nacar::test::FixedZone{std::chrono::minutes{1}};

  const auto before = east.toInstant(
      nacar::ToInstantInput{.date = 0y / 1 / 1,
                            .time = civilTime(0, 0),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto after = west.toInstant(
      nacar::ToInstantInput{.date = 9999y / 12 / 31,
                            .time = civilTime(23, 59),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE_FALSE(before.has_value());
  CHECK(nacar::is(before.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
  REQUIRE_FALSE(after.has_value());
  CHECK(nacar::is(after.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE(
    "FixedZone startOfDay rejects a day whose start falls before 0000 UTC")
{
  const auto start =
      nacar::test::FixedZone{std::chrono::minutes{1}}.startOfDay(0y / 1 / 1);
  const auto earliest =
      nacar::test::FixedZone{std::chrono::minutes{1439}}.startOfDay(0y / 1 / 1);

  REQUIRE_FALSE(start.has_value());
  CHECK(nacar::is(start.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
  REQUIRE_FALSE(earliest.has_value());
  CHECK(nacar::is(earliest.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE("FixedZone toInstant rejects an invalid date")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{0}};
  const auto date =
      GENERATE(as<nacar::CivilDate>{}, 2026y / 2 / 30, 2026y / 13 / 1,
               10000y / 1 / 1, -1y / 1 / 1, nacar::CivilDate{});

  const auto instant = zone.toInstant(
      nacar::ToInstantInput{.date = date,
                            .time = civilTime(12, 0),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("FixedZone startOfDay rejects an invalid date")
{
  const auto date = GENERATE(as<nacar::CivilDate>{}, 2026y / 2 / 30,
                             10000y / 1 / 1, -1y / 1 / 1, nacar::CivilDate{});

  const auto start =
      nacar::test::FixedZone{std::chrono::minutes{0}}.startOfDay(date);

  REQUIRE_FALSE(start.has_value());
  CHECK(nacar::is(start.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("FixedZone toInstant rejects a time outside the day")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{0}};
  const auto time = GENERATE(as<nacar::CivilTime>{},
                             nacar::CivilTime{std::chrono::minutes{24 * 60}},
                             nacar::CivilTime{std::chrono::minutes{-1}});

  const auto instant = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 12 / 14,
                            .time = time,
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::INVALID_TIME));
}

TEST_CASE("FixedZone dateOf and timeOf floor instants before the epoch")
{
  const auto utc = nacar::test::FixedZone{std::chrono::minutes{0}};
  const auto ahead = nacar::test::FixedZone{std::chrono::minutes{60}};
  const auto behind = nacar::test::FixedZone{std::chrono::minutes{-300}};
  const auto instant = instantOf("1969-12-31T23:30:00Z");

  CHECK(utc.dateOf(instant) == 1969y / 12 / 31);
  CHECK(utc.timeOf(instant).hours() == std::chrono::hours{23});
  CHECK(utc.timeOf(instant).minutes() == std::chrono::minutes{30});
  CHECK(ahead.dateOf(instant) == 1970y / 1 / 1);
  CHECK(ahead.timeOf(instant).hours() == std::chrono::hours{0});
  CHECK(ahead.timeOf(instant).minutes() == std::chrono::minutes{30});
  CHECK(behind.dateOf(instant) == 1969y / 12 / 31);
  CHECK(behind.timeOf(instant).hours() == std::chrono::hours{18});
  CHECK(behind.timeOf(instant).minutes() == std::chrono::minutes{30});
}

TEST_CASE("FixedZone dateOf moves back across midnight for a negative offset")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{-300}};
  const auto instant = instantOf("2026-12-15T03:59:00Z");

  CHECK(zone.dateOf(instant) == 2026y / 12 / 14);
  CHECK(zone.timeOf(instant).hours() == std::chrono::hours{22});
  CHECK(zone.timeOf(instant).minutes() == std::chrono::minutes{59});
}

TEST_CASE(
    "FixedZone dateOf and timeOf handle the largest and smallest instants")
{
  const auto largest =
      nacar::instantFromEpochMs(std::numeric_limits<std::int64_t>::max());
  const auto smallest =
      nacar::instantFromEpochMs(std::numeric_limits<std::int64_t>::min());
  const auto utc = nacar::test::FixedZone{std::chrono::minutes{0}};
  const auto ahead = nacar::test::FixedZone{std::chrono::minutes{330}};
  const auto behind = nacar::test::FixedZone{std::chrono::minutes{-1439}};

  CHECK_FALSE(utc.dateOf(largest).ok());
  CHECK(utc.timeOf(largest).hours() == std::chrono::hours{7});
  CHECK(utc.timeOf(largest).minutes() == std::chrono::minutes{12});
  CHECK_FALSE(ahead.dateOf(largest).ok());
  CHECK(ahead.timeOf(largest).hours() == std::chrono::hours{12});
  CHECK(ahead.timeOf(largest).minutes() == std::chrono::minutes{42});
  CHECK_FALSE(behind.dateOf(largest).ok());
  CHECK(behind.timeOf(largest).hours() == std::chrono::hours{7});
  CHECK(behind.timeOf(largest).minutes() == std::chrono::minutes{13});
  CHECK_FALSE(utc.dateOf(smallest).ok());
  CHECK(utc.timeOf(smallest).hours() == std::chrono::hours{16});
  CHECK(utc.timeOf(smallest).minutes() == std::chrono::minutes{47});
  CHECK(ahead.timeOf(smallest).hours() == std::chrono::hours{22});
  CHECK(ahead.timeOf(smallest).minutes() == std::chrono::minutes{17});
  CHECK_FALSE(behind.dateOf(smallest).ok());
  CHECK(behind.timeOf(smallest).hours() == std::chrono::hours{16});
  CHECK(behind.timeOf(smallest).minutes() == std::chrono::minutes{48});
}

TEST_CASE("FixedZone dateOf is not a valid date when the local date leaves "
          "0000 to 9999")
{
  const auto utc = nacar::test::FixedZone{std::chrono::minutes{0}};
  const auto ahead = nacar::test::FixedZone{std::chrono::minutes{120}};
  const auto behind = nacar::test::FixedZone{std::chrono::minutes{-60}};
  const auto distant = nacar::instantFromEpochMs(
      nacar::epochMs(instantOf("2026-06-15T00:00:00Z")) +
      164LL * 146097 * 86400000LL);

  CHECK(utc.dateOf(instantOf("0000-01-01T00:00:00Z")) == 0y / 1 / 1);
  CHECK(utc.dateOf(instantOf("9999-12-31T12:00:00Z")) == 9999y / 12 / 31);
  CHECK_FALSE(behind.dateOf(instantOf("0000-01-01T00:30:00Z")).ok());
  CHECK_FALSE(ahead.dateOf(instantOf("9999-12-31T23:00:00Z")).ok());
  CHECK_FALSE(utc.dateOf(distant).ok());
}

TEST_CASE("FixedZone dateOf keeps February in the same calendar year")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{0}};

  CHECK(zone.dateOf(instantOf("2028-02-29T12:00:00Z")) == 2028y / 2 / 29);
  CHECK(zone.dateOf(instantOf("2027-02-28T23:30:00Z")) == 2027y / 2 / 28);
  CHECK(zone.dateOf(instantOf("2026-03-01T00:00:00Z")) == 2026y / 3 / 1);
}

TEST_CASE("FixedZone dateOf follows the leap rules at century and 400-year "
          "boundaries")
{
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{0}};

  CHECK(zone.dateOf(instantOf("2000-02-29T12:00:00Z")) == 2000y / 2 / 29);
  CHECK(zone.dateOf(instantOf("2000-03-01T12:00:00Z")) == 2000y / 3 / 1);
  CHECK(zone.dateOf(instantOf("1900-02-28T12:00:00Z")) == 1900y / 2 / 28);
  CHECK(zone.dateOf(instantOf("1900-03-01T12:00:00Z")) == 1900y / 3 / 1);
  CHECK(zone.dateOf(instantOf("2100-02-28T12:00:00Z")) == 2100y / 2 / 28);
  CHECK(zone.dateOf(instantOf("2100-03-01T12:00:00Z")) == 2100y / 3 / 1);
}
