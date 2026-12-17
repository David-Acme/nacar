#include "base/time/zone-fields.hxx"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

namespace
{
constexpr std::size_t CALLERS = 8;

nacar::Instant instantOf(std::string_view text)
{
  const auto instant = nacar::parseInstant(text);
  REQUIRE(instant.has_value());
  return *instant;
}

const nacar::TimeZone& zoneNamed(std::string_view name)
{
  const auto zone = nacar::findTimeZone(name);
  REQUIRE(zone.has_value());
  return **zone;
}

void checkSameOffsets(std::string_view link, std::string_view target)
{
  const auto& linked = zoneNamed(link);
  const auto& zone = zoneNamed(target);

  for (const auto* text : {"1941-06-01T00:00:00Z", "1945-06-01T00:00:00Z",
                           "2026-06-15T00:00:00Z", "2026-12-15T12:00:00Z"}) {
    CHECK(linked.offsetAt(instantOf(text)) == zone.offsetAt(instantOf(text)));
  }
}

nacar::CivilTime civilTime(int hour, int minute)
{
  return nacar::CivilTime{std::chrono::minutes{hour * 60 + minute}};
}

}

TEST_CASE("findTimeZone resolves a zone name with its canonical name")
{
  const auto& zone = zoneNamed("America/New_York");

  CHECK(zone.name() == "America/New_York");
}

TEST_CASE("findTimeZone resolves a link to the zone it points at")
{
  const auto& link = zoneNamed("US/Eastern");
  const auto& zone = zoneNamed("America/New_York");

  CHECK(link.name() == "US/Eastern");
  CHECK(link.toInstant(
            nacar::ToInstantInput{.date = 2026y / 12 / 14,
                                  .time = civilTime(9, 15),
                                  .ambiguity = nacar::Ambiguity::earliest}) ==
        zone.toInstant(
            nacar::ToInstantInput{.date = 2026y / 12 / 14,
                                  .time = civilTime(9, 15),
                                  .ambiguity = nacar::Ambiguity::earliest}));
}

TEST_CASE("findTimeZone keeps the requested name of a link")
{
  const auto name = GENERATE(as<std::string_view>{}, "US/Eastern",
                             "Asia/Calcutta", "Europe/Kiev", "America/Godthab");

  CHECK(zoneNamed(name).name() == name);
}

TEST_CASE("a link has the offsets of its target at several instants")
{
  checkSameOffsets("US/Eastern", "America/New_York");
  checkSameOffsets("Asia/Calcutta", "Asia/Kolkata");
  checkSameOffsets("Europe/Kiev", "Europe/Kyiv");
  checkSameOffsets("America/Godthab", "America/Nuuk");
  CHECK(
      zoneNamed("Asia/Calcutta").offsetAt(instantOf("2026-06-15T00:00:00Z")) ==
      std::chrono::minutes{330});
}

TEST_CASE("findTimeZone rejects a name that is not an IANA zone")
{
  const auto name = GENERATE(as<std::string_view>{}, "Not/AZone", "", "America",
                             "Z", "zzz", "~", "america/new_york",
                             "America/New_York ", "America/New_York/",
                             "../zoneinfo/UTC", "Etc/GMT+", "US/Eastern/");

  const auto zone = nacar::findTimeZone(name);

  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::UNKNOWN_TIME_ZONE));
}

TEST_CASE("findTimeZone rejects an overlong name without reading past it")
{
  const auto name = std::string(100000, 'A');

  const auto zone = nacar::findTimeZone(name);

  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::UNKNOWN_TIME_ZONE));
}

TEST_CASE("findTimeZone keeps the rejected name as the detail of the error")
{
  const auto zone = nacar::findTimeZone("America/New_York ");

  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::UNKNOWN_TIME_ZONE));
  CHECK(zone.error().detail == "America/New_York ");
}

TEST_CASE("findTimeZone returns the same zone object for the same name")
{
  const auto first = nacar::findTimeZone("America/New_York");
  const auto second = nacar::findTimeZone("America/New_York");

  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK(*first == *second);
}

TEST_CASE(
    "findTimeZone gives every caller one shared zone object across threads")
{
  std::vector<const nacar::TimeZone*> seen(CALLERS, nullptr);
  {
    std::vector<std::jthread> callers;
    for (auto index = std::size_t{0}; index < CALLERS; ++index) {
      callers.emplace_back([&seen, index] {
        const auto zone = nacar::findTimeZone("Europe/Madrid");
        seen[index] = zone.value();
      });
    }
  }

  for (const auto* zone : seen) {
    CHECK(zone == seen.front());
  }
  REQUIRE(seen.front() != nullptr);
  CHECK(seen.front()->name() == "Europe/Madrid");
}

TEST_CASE("systemTimeZone names a zone and always returns the same object")
{
  const auto& first = nacar::systemTimeZone();
  const auto& second = nacar::systemTimeZone();

  CHECK_FALSE(first.name().empty());
  CHECK(&first == &second);
}

TEST_CASE("findSystemTimeZone and systemTimeZone agree on the zone")
{
  const auto found = nacar::findSystemTimeZone();

  if (found.has_value()) {
    CHECK(*found == &nacar::systemTimeZone());
    CHECK(*nacar::findTimeZone((*found)->name()) == *found);
  }
  else {
    CHECK(
        (nacar::is(found.error(), nacar::time_errors::TZDATA_UNAVAILABLE) ||
         nacar::is(found.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME) ||
         nacar::is(found.error(), nacar::time_errors::UNKNOWN_TIME_ZONE) ||
         nacar::is(found.error(), nacar::time_errors::INVALID_TZIF)));
    CHECK(nacar::systemTimeZone().name() == "UTC");
  }
}

TEST_CASE("toInstant converts a unique local time with the offset in effect")
{
  const auto& zone = zoneNamed("America/New_York");

  const auto instant = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 12 / 14,
                            .time = civilTime(9, 15),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE(instant.has_value());
  CHECK(*instant == instantOf("2026-12-14T14:15:00Z"));
}

TEST_CASE("toInstant reports a local time skipped by a daylight saving gap")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto minute = GENERATE(as<int>{}, 0, 30, 59);

  const auto instant = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 3 / 8,
                            .time = civilTime(2, minute),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::NONEXISTENT_LOCAL_TIME));
}

TEST_CASE(
    "toInstant accepts the first local minute after a daylight saving gap")
{
  const auto& zone = zoneNamed("America/New_York");

  const auto before = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 3 / 8,
                            .time = civilTime(1, 59),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto after = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 3 / 8,
                            .time = civilTime(3, 0),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE(before.has_value());
  REQUIRE(after.has_value());
  CHECK(*before == instantOf("2026-03-08T06:59:00Z"));
  CHECK(*after == instantOf("2026-03-08T07:00:00Z"));
}

TEST_CASE(
    "toInstant picks the earlier or later instant for a repeated local time")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto minute = GENERATE(as<int>{}, 0, 30, 59);
  const auto earliest = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(1, minute),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto latest = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(1, minute),
                            .ambiguity = nacar::Ambiguity::latest});

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(nacar::epochMs(*earliest) + 3600000 == nacar::epochMs(*latest));
}

TEST_CASE("toInstant returns the documented instants for a repeated local time")
{
  const auto& zone = zoneNamed("America/New_York");

  const auto earliest = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(1, 30),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto latest = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(1, 30),
                            .ambiguity = nacar::Ambiguity::latest});

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(*earliest == instantOf("2026-11-01T05:30:00Z"));
  CHECK(*latest == instantOf("2026-11-01T06:30:00Z"));
}

TEST_CASE("toInstant rejects a repeated local time when the policy is reject")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto minute = GENERATE(as<int>{}, 0, 59);

  const auto instant = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(1, minute),
                            .ambiguity = nacar::Ambiguity::reject});

  REQUIRE_FALSE(instant.has_value());
  CHECK(nacar::is(instant.error(), nacar::time_errors::AMBIGUOUS_LOCAL_TIME));
}

TEST_CASE("toInstant reads the local time after a repeated hour as unique")
{
  const auto& zone = zoneNamed("America/New_York");

  const auto after = zone.toInstant(
      nacar::ToInstantInput{.date = 2026y / 11 / 1,
                            .time = civilTime(2, 0),
                            .ambiguity = nacar::Ambiguity::reject});

  REQUIRE(after.has_value());
  CHECK(*after == instantOf("2026-11-01T07:00:00Z"));
}

TEST_CASE("toInstant rejects an invalid date")
{
  const auto& zone = zoneNamed("America/New_York");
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

TEST_CASE("toInstant rejects a time outside the day")
{
  const auto& zone = zoneNamed("America/New_York");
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

TEST_CASE("toInstant rejects a result outside 0000 to 9999 UTC")
{
  const auto& newYork = zoneNamed("America/New_York");
  const auto& kolkata = zoneNamed("Asia/Kolkata");

  const auto past = kolkata.toInstant(
      nacar::ToInstantInput{.date = 0y / 1 / 1,
                            .time = civilTime(0, 0),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto future = newYork.toInstant(
      nacar::ToInstantInput{.date = 9999y / 12 / 31,
                            .time = civilTime(23, 59),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE_FALSE(past.has_value());
  CHECK(nacar::is(past.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
  REQUIRE_FALSE(future.has_value());
  CHECK(nacar::is(future.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE("toInstant accepts the first and last minute of the supported range")
{
  const auto& utc = zoneNamed("UTC");
  const auto& kiritimati = zoneNamed("Pacific/Kiritimati");

  const auto first = utc.toInstant(
      nacar::ToInstantInput{.date = 0y / 1 / 1,
                            .time = civilTime(0, 0),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto last = kiritimati.toInstant(
      nacar::ToInstantInput{.date = 9999y / 12 / 31,
                            .time = civilTime(23, 59),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE(first.has_value());
  REQUIRE(last.has_value());
  CHECK(nacar::epochMs(*first) == -62167219200000);
  CHECK(*last == instantOf("9999-12-31T09:59:00Z"));
}

TEST_CASE("startOfDay is the instant the day begins when midnight exists")
{
  const auto& newYork = zoneNamed("America/New_York");

  const auto winter = newYork.startOfDay(2026y / 3 / 8);
  const auto summer = newYork.startOfDay(2026y / 11 / 1);

  REQUIRE(winter.has_value());
  REQUIRE(summer.has_value());
  CHECK(*winter == instantOf("2026-03-08T05:00:00Z"));
  CHECK(*summer == instantOf("2026-11-01T04:00:00Z"));
}

TEST_CASE("startOfDay is the instant a daylight saving gap ends when midnight "
          "is skipped")
{
  const auto& santiago = zoneNamed("America/Santiago");
  const auto& havana = zoneNamed("America/Havana");

  const auto santiagoStart = santiago.startOfDay(2022y / 9 / 11);
  const auto havanaStart = havana.startOfDay(2026y / 3 / 8);

  REQUIRE(santiagoStart.has_value());
  REQUIRE(havanaStart.has_value());
  CHECK(*santiagoStart == instantOf("2022-09-11T04:00:00Z"));
  CHECK(*havanaStart == instantOf("2026-03-08T05:00:00Z"));
}

TEST_CASE("startOfDay of a skipped day is the start of the day after it")
{
  const auto& apia = zoneNamed("Pacific/Apia");

  const auto skipped = apia.startOfDay(2011y / 12 / 30);

  REQUIRE(skipped.has_value());
  CHECK(*skipped == instantOf("2011-12-30T10:00:00Z"));
  CHECK(*skipped == *apia.startOfDay(2011y / 12 / 31));
}

TEST_CASE("startOfDay uses the offset in effect at midnight on a non-gap day")
{
  const auto& santiago = zoneNamed("America/Santiago");

  const auto start = santiago.startOfDay(2022y / 4 / 2);

  REQUIRE(start.has_value());
  CHECK(*start == instantOf("2022-04-02T03:00:00Z"));
}

TEST_CASE("startOfDay takes the earlier instant when midnight is repeated")
{
  const auto& havana = zoneNamed("America/Havana");

  const auto start = havana.startOfDay(2025y / 11 / 2);

  REQUIRE(start.has_value());
  CHECK(*start == instantOf("2025-11-02T04:00:00Z"));
}

TEST_CASE(
    "toInstant reports a local time skipped by a gap that starts at midnight")
{
  const auto& santiago = zoneNamed("America/Santiago");

  const auto skipped = santiago.toInstant(
      nacar::ToInstantInput{.date = 2022y / 9 / 11,
                            .time = civilTime(0, 30),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto after = santiago.toInstant(
      nacar::ToInstantInput{.date = 2022y / 9 / 11,
                            .time = civilTime(1, 0),
                            .ambiguity = nacar::Ambiguity::earliest});

  REQUIRE_FALSE(skipped.has_value());
  CHECK(nacar::is(skipped.error(), nacar::time_errors::NONEXISTENT_LOCAL_TIME));
  REQUIRE(after.has_value());
  CHECK(*after == instantOf("2022-09-11T04:00:00Z"));
}

TEST_CASE("toInstant resolves a repeated midnight by policy on the same day")
{
  const auto& havana = zoneNamed("America/Havana");

  const auto earliest = havana.toInstant(
      nacar::ToInstantInput{.date = 2025y / 11 / 2,
                            .time = civilTime(0, 30),
                            .ambiguity = nacar::Ambiguity::earliest});
  const auto latest = havana.toInstant(
      nacar::ToInstantInput{.date = 2025y / 11 / 2,
                            .time = civilTime(0, 30),
                            .ambiguity = nacar::Ambiguity::latest});
  const auto rejected = havana.toInstant(
      nacar::ToInstantInput{.date = 2025y / 11 / 2,
                            .time = civilTime(0, 30),
                            .ambiguity = nacar::Ambiguity::reject});

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(*earliest == instantOf("2025-11-02T04:30:00Z"));
  CHECK(*latest == instantOf("2025-11-02T05:30:00Z"));
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::time_errors::AMBIGUOUS_LOCAL_TIME));
}

TEST_CASE("startOfDay rejects an invalid date")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto date = GENERATE(as<nacar::CivilDate>{}, 2026y / 2 / 30,
                             10000y / 1 / 1, -1y / 1 / 1, nacar::CivilDate{});

  const auto start = zone.startOfDay(date);

  REQUIRE_FALSE(start.has_value());
  CHECK(nacar::is(start.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("startOfDay rejects a day that begins outside 0000 to 9999 UTC")
{
  const auto& kolkata = zoneNamed("Asia/Kolkata");

  const auto start = kolkata.startOfDay(0y / 1 / 1);

  REQUIRE_FALSE(start.has_value());
  CHECK(nacar::is(start.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE("dateOf and timeOf give the local civil fields of an instant")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto instant = instantOf("2026-12-15T03:59:00Z");

  CHECK(zone.dateOf(instant) == 2026y / 12 / 14);
  CHECK(zone.timeOf(instant).hours() == std::chrono::hours{22});
  CHECK(zone.timeOf(instant).minutes() == std::chrono::minutes{59});
}

TEST_CASE("dateOf and timeOf floor instants before the epoch")
{
  const auto& zone = zoneNamed("America/New_York");

  CHECK(zone.dateOf(instantOf("1970-01-01T00:00:00Z")) == 1969y / 12 / 31);
  CHECK(zone.timeOf(instantOf("1970-01-01T00:00:00Z")).hours() ==
        std::chrono::hours{19});
  CHECK(zone.dateOf(instantOf("1969-12-31T23:59:59.999Z")) == 1969y / 12 / 31);
  CHECK(zone.timeOf(instantOf("1969-12-31T23:59:59.999Z")).minutes() ==
        std::chrono::minutes{59});
}

TEST_CASE("offsetAt follows daylight saving time")
{
  const auto& zone = zoneNamed("America/New_York");

  CHECK(zone.offsetAt(instantOf("2026-12-14T15:30:00Z")) ==
        std::chrono::minutes{-300});
  CHECK(zone.offsetAt(instantOf("2026-07-01T12:00:00Z")) ==
        std::chrono::minutes{-240});
}

TEST_CASE("dateOf and timeOf handle the largest and smallest instants")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto largest =
      nacar::instantFromEpochMs(std::numeric_limits<std::int64_t>::max());
  const auto smallest =
      nacar::instantFromEpochMs(std::numeric_limits<std::int64_t>::min());

  CHECK_FALSE(zone.dateOf(largest).ok());
  CHECK(zone.timeOf(largest).hours() == std::chrono::hours{2});
  CHECK(zone.timeOf(largest).minutes() == std::chrono::minutes{12});
  CHECK_FALSE(zone.dateOf(smallest).ok());
  CHECK(zone.timeOf(smallest).hours() == std::chrono::hours{11});
  CHECK(zone.timeOf(smallest).minutes() == std::chrono::minutes{51});
}

TEST_CASE("dateOf is not a valid date when the local date leaves 0000 to 9999")
{
  const auto& utc = zoneNamed("Etc/UTC");
  const auto& newYork = zoneNamed("America/New_York");
  const auto& kiritimati = zoneNamed("Pacific/Kiritimati");
  const auto distant = nacar::instantFromEpochMs(
      nacar::epochMs(instantOf("2026-06-15T00:00:00Z")) +
      164LL * 146097 * 86400000LL);

  CHECK(utc.dateOf(instantOf("0000-01-01T00:00:00Z")) == 0y / 1 / 1);
  CHECK(utc.dateOf(instantOf("9999-12-31T12:00:00Z")) == 9999y / 12 / 31);
  CHECK_FALSE(newYork.dateOf(instantOf("0000-01-01T00:30:00Z")).ok());
  CHECK_FALSE(kiritimati.dateOf(instantOf("9999-12-31T11:00:00Z")).ok());
  CHECK_FALSE(utc.dateOf(distant).ok());
  CHECK_FALSE(utc.dateOf(nacar::instantFromEpochMs(
                             std::numeric_limits<std::int64_t>::max()))
                  .ok());
  CHECK_FALSE(utc.dateOf(nacar::instantFromEpochMs(
                             std::numeric_limits<std::int64_t>::min()))
                  .ok());
}

TEST_CASE("offsetAt uses the offset of the last supported instant past 9999")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto largest =
      nacar::instantFromEpochMs(std::numeric_limits<std::int64_t>::max());

  CHECK(zone.offsetAt(largest) == std::chrono::minutes{-300});
}

TEST_CASE("offsetAt truncates a sub-minute local mean time offset toward zero")
{
  const auto& zone = zoneNamed("America/New_York");
  const auto smallest =
      nacar::instantFromEpochMs(std::numeric_limits<std::int64_t>::min());

  CHECK(zone.offsetAt(smallest) == std::chrono::minutes{-296});
}

TEST_CASE(
    "dateOf keeps February in the same calendar year for a zone with an offset")
{
  const auto& zone = zoneNamed("America/New_York");

  CHECK(zone.dateOf(instantOf("2026-02-28T12:00:00Z")) == 2026y / 2 / 28);
  CHECK(zone.dateOf(instantOf("2026-03-01T04:00:00Z")) == 2026y / 2 / 28);
  CHECK(zone.timeOf(instantOf("2026-03-01T04:00:00Z")).hours() ==
        std::chrono::hours{23});
}

TEST_CASE(
    "zone fields accept the last supported second and reject the one after it")
{
  const auto last = nacar::zone_fields::LAST_SUPPORTED_SECOND;

  CHECK(nacar::zone_fields::instantOfSeconds(last).has_value());
  CHECK_FALSE(nacar::zone_fields::instantOfSeconds(last + 1).has_value());
}
