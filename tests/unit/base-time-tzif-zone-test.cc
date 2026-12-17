#include "base/time/tzif-time-zone.hxx"
#include "tz-bytes.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std::chrono_literals;

namespace
{
using nacar::Ambiguity;
using nacar::CivilDate;
using nacar::CivilTime;
using nacar::Instant;
using nacar::ToInstantInput;
using nacar::tz_detail::TzifTimeZone;
using nacar::tz_fixture::TypeSpec;
using nacar::tz_fixture::TzifSpec;

Instant instantOf(std::string_view text)
{
  const auto instant = nacar::parseInstant(text);
  REQUIRE(instant.has_value());
  return *instant;
}

std::int64_t secondsOf(std::string_view text)
{
  return nacar::epochMs(instantOf(text)) / 1000;
}

std::unique_ptr<TzifTimeZone> zoneOf(const TzifSpec& spec)
{
  auto zone =
      TzifTimeZone::create("Test/Zone", nacar::tz_fixture::encodeTzif(spec));
  REQUIRE(zone.has_value());
  return std::move(*zone);
}

struct TypeOfSpec
{
  std::int32_t utcOffsetSeconds;
  bool isDst;
  std::uint8_t designation;
};

TypeSpec typeOf(TypeOfSpec spec)
{
  return TypeSpec{.utcOffsetSeconds = spec.utcOffsetSeconds,
                  .isDst = spec.isDst,
                  .designation = spec.designation};
}

TzifSpec newYorkLike()
{
  auto spec = TzifSpec{};
  spec.transitionTimes = {secondsOf("2025-03-09T07:00:00Z"),
                          secondsOf("2025-11-02T06:00:00Z")};
  spec.transitionTypes = {1, 0};
  spec.types = {typeOf(TypeOfSpec{.utcOffsetSeconds = -18000,
                                  .isDst = false,
                                  .designation = 0}),
                typeOf(TypeOfSpec{.utcOffsetSeconds = -14400,
                                  .isDst = true,
                                  .designation = 4})};
  spec.designations = std::string{"EST\0EDT\0", 8};
  return spec;
}

std::chrono::minutes minutesOfDay(const CivilTime& time)
{
  return std::chrono::duration_cast<std::chrono::minutes>(time.hours()) +
         time.minutes();
}

ToInstantInput localAt(CivilDate date, int minutesOfDay)
{
  return ToInstantInput{.date = date,
                        .time = CivilTime{std::chrono::minutes{minutesOfDay}},
                        .ambiguity = Ambiguity::earliest};
}

ToInstantInput withAmbiguity(ToInstantInput input, Ambiguity ambiguity)
{
  input.ambiguity = ambiguity;
  return input;
}
}

TEST_CASE("TzifTimeZone reports the name it was created with")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->name() == "Test/Zone");
}

TEST_CASE("TzifTimeZone create reports malformed data as invalid TZif")
{
  const auto zone =
      TzifTimeZone::create("Broken", std::vector<std::uint8_t>{1, 2});

  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::INVALID_TZIF));
}

TEST_CASE("TzifTimeZone uses the first type before the first transition")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->offsetAt(instantOf("2020-01-01T00:00:00Z")) ==
        std::chrono::minutes{-300});
}

TEST_CASE("TzifTimeZone follows the transitions in its offsets")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->offsetAt(instantOf("2025-07-01T12:00:00Z")) ==
        std::chrono::minutes{-240});
  CHECK(zone->offsetAt(instantOf("2025-12-01T12:00:00Z")) ==
        std::chrono::minutes{-300});
}

TEST_CASE("TzifTimeZone gives the local date and time of an instant")
{
  const auto zone = zoneOf(newYorkLike());
  const auto instant = instantOf("2025-07-01T03:30:00Z");

  CHECK(zone->dateOf(instant) == CivilDate{2025y / 6 / 30});
  CHECK(minutesOfDay(zone->timeOf(instant)) ==
        std::chrono::minutes{23 * 60 + 30});
}

TEST_CASE("TzifTimeZone resolves a unique local time with its offset")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->toInstant(localAt(2025y / 7 / 1, 12 * 60)) ==
        instantOf("2025-07-01T16:00:00Z"));
}

TEST_CASE("TzifTimeZone rejects local times skipped by the spring change")
{
  const auto zone = zoneOf(newYorkLike());
  const auto skipped = localAt(2025y / 3 / 9, 2 * 60 + 30);

  for (const auto ambiguity :
       {Ambiguity::earliest, Ambiguity::latest, Ambiguity::reject}) {
    CAPTURE(static_cast<int>(ambiguity));
    const auto result = zone->toInstant(withAmbiguity(skipped, ambiguity));
    REQUIRE_FALSE(result.has_value());
    CHECK(
        nacar::is(result.error(), nacar::time_errors::NONEXISTENT_LOCAL_TIME));
  }
}

TEST_CASE("TzifTimeZone resolves times on both sides of the spring change")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->toInstant(localAt(2025y / 3 / 9, 1 * 60 + 59)) ==
        instantOf("2025-03-09T06:59:00Z"));
  CHECK(zone->toInstant(localAt(2025y / 3 / 9, 3 * 60)) ==
        instantOf("2025-03-09T07:00:00Z"));
}

TEST_CASE("TzifTimeZone resolves a repeated local time by its ambiguity")
{
  const auto zone = zoneOf(newYorkLike());
  const auto repeated = localAt(2025y / 11 / 2, 1 * 60 + 30);

  CHECK(zone->toInstant(withAmbiguity(repeated, Ambiguity::earliest)) ==
        instantOf("2025-11-02T05:30:00Z"));
  CHECK(zone->toInstant(withAmbiguity(repeated, Ambiguity::latest)) ==
        instantOf("2025-11-02T06:30:00Z"));
  const auto rejected =
      zone->toInstant(withAmbiguity(repeated, Ambiguity::reject));
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::time_errors::AMBIGUOUS_LOCAL_TIME));
}

TEST_CASE(
    "TzifTimeZone treats the first minute after a repeated hour as unique")
{
  const auto zone = zoneOf(newYorkLike());
  const auto after = localAt(2025y / 11 / 2, 2 * 60);
  const auto last = localAt(2025y / 11 / 2, 1 * 60 + 59);

  CHECK(zone->toInstant(withAmbiguity(after, Ambiguity::reject)) ==
        instantOf("2025-11-02T07:00:00Z"));
  const auto rejected = zone->toInstant(withAmbiguity(last, Ambiguity::reject));
  REQUIRE_FALSE(rejected.has_value());
  CHECK(nacar::is(rejected.error(), nacar::time_errors::AMBIGUOUS_LOCAL_TIME));
}

TEST_CASE("TzifTimeZone starts a normal day at its first local midnight")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->startOfDay(2025y / 7 / 1) == instantOf("2025-07-01T04:00:00Z"));
}

TEST_CASE(
    "TzifTimeZone starts a day whose midnight is skipped at the change instant")
{
  auto spec = TzifSpec{};
  spec.transitionTimes = {secondsOf("2025-09-07T00:00:00Z")};
  spec.transitionTypes = {1};
  spec.types = {typeOf(TypeOfSpec{.utcOffsetSeconds = 0,
                                  .isDst = false,
                                  .designation = 0}),
                typeOf(TypeOfSpec{.utcOffsetSeconds = 3600,
                                  .isDst = false,
                                  .designation = 0})};
  const auto zone = zoneOf(spec);

  CHECK(zone->startOfDay(2025y / 9 / 7) == instantOf("2025-09-07T00:00:00Z"));
  const auto skipped = zone->toInstant(localAt(2025y / 9 / 7, 30));
  REQUIRE_FALSE(skipped.has_value());
  CHECK(nacar::is(skipped.error(), nacar::time_errors::NONEXISTENT_LOCAL_TIME));
}

TEST_CASE(
    "TzifTimeZone starts a day whose midnight repeats at the earlier instant")
{
  auto spec = TzifSpec{};
  spec.transitionTimes = {secondsOf("2025-11-02T00:00:00Z")};
  spec.transitionTypes = {1};
  spec.types = {typeOf(TypeOfSpec{.utcOffsetSeconds = 3600,
                                  .isDst = true,
                                  .designation = 0}),
                typeOf(TypeOfSpec{.utcOffsetSeconds = 0,
                                  .isDst = false,
                                  .designation = 0})};
  const auto zone = zoneOf(spec);

  CHECK(zone->startOfDay(2025y / 11 / 2) == instantOf("2025-11-01T23:00:00Z"));
  CHECK(zone->toInstant(
            withAmbiguity(localAt(2025y / 11 / 2, 0), Ambiguity::latest)) ==
        instantOf("2025-11-02T00:00:00Z"));
}

TEST_CASE("TzifTimeZone rejects a date outside years 0 to 9999")
{
  const auto zone = zoneOf(newYorkLike());

  const auto tooLate = zone->toInstant(localAt(CivilDate{10000y / 1 / 1}, 0));
  REQUIRE_FALSE(tooLate.has_value());
  CHECK(nacar::is(tooLate.error(), nacar::time_errors::INVALID_DATE));

  const auto noSuchDay = zone->startOfDay(CivilDate{2025y / 2 / 30});
  REQUIRE_FALSE(noSuchDay.has_value());
  CHECK(nacar::is(noSuchDay.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("TzifTimeZone rejects a local time whose instant is outside the "
          "supported range")
{
  auto spec = TzifSpec{};
  spec.types = {typeOf(
      TypeOfSpec{.utcOffsetSeconds = 3600, .isDst = false, .designation = 0})};
  const auto zone = zoneOf(spec);

  const auto result = zone->toInstant(localAt(0y / 1 / 1, 0));
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::time_errors::INSTANT_OUT_OF_RANGE));
}

TEST_CASE("TzifTimeZone gives an invalid date for an instant before year 0")
{
  auto spec = TzifSpec{};
  spec.types = {typeOf(
      TypeOfSpec{.utcOffsetSeconds = -3600, .isDst = false, .designation = 0})};
  const auto zone = zoneOf(spec);
  const auto instant = instantOf("0000-01-01T00:00:00Z");

  CHECK_FALSE(zone->dateOf(instant).ok());
  CHECK(minutesOfDay(zone->timeOf(instant)) == std::chrono::minutes{23 * 60});
}

TEST_CASE("TzifTimeZone keeps the offset of the last supported instant beyond "
          "year 9999")
{
  const auto zone = zoneOf(newYorkLike());
  const auto beyond = nacar::instantFromEpochMs(3'000'000'000'000'000);

  CHECK(zone->offsetAt(beyond) == std::chrono::minutes{-300});
  CHECK_FALSE(zone->dateOf(beyond).ok());
}

TEST_CASE("TzifTimeZone uses the offsets at the range ends outside the range")
{
  auto late = newYorkLike();
  late.footer = "EST5EDT,M3.2.0,M11.1.0";
  CHECK(zoneOf(late)->offsetAt(nacar::instantFromEpochMs(
            253'419'278'400'000)) == std::chrono::minutes{-300});

  auto early = TzifSpec{};
  early.transitionTimes = {-62'482'838'400};
  early.transitionTypes = {1};
  early.types = {typeOf(TypeOfSpec{.utcOffsetSeconds = 0,
                                   .isDst = false,
                                   .designation = 0}),
                 typeOf(TypeOfSpec{.utcOffsetSeconds = 3600,
                                   .isDst = false,
                                   .designation = 0})};
  CHECK(zoneOf(early)->offsetAt(nacar::instantFromEpochMs(
            -63'729'504'000'000)) == std::chrono::minutes{60});
}

TEST_CASE("TzifTimeZone truncates a sub-minute offset toward zero in offsetAt")
{
  auto spec = TzifSpec{};
  spec.types = {typeOf(TypeOfSpec{.utcOffsetSeconds = -17762,
                                  .isDst = false,
                                  .designation = 0})};
  const auto zone = zoneOf(spec);

  CHECK(zone->offsetAt(instantOf("2000-01-01T12:00:00Z")) ==
        std::chrono::minutes{-296});
  CHECK(zone->toInstant(localAt(2000y / 1 / 1, 12 * 60)) ==
        instantOf("2000-01-01T16:56:02Z"));
}

TEST_CASE("TzifTimeZone with no transitions keeps its only type everywhere")
{
  auto spec = TzifSpec{};
  spec.types = {typeOf(
      TypeOfSpec{.utcOffsetSeconds = 3600, .isDst = false, .designation = 0})};
  const auto zone = zoneOf(spec);

  CHECK(zone->offsetAt(instantOf("1900-06-01T00:00:00Z")) ==
        std::chrono::minutes{60});
  CHECK(zone->offsetAt(instantOf("2100-06-01T00:00:00Z")) ==
        std::chrono::minutes{60});
  CHECK(zone->startOfDay(2050y / 4 / 4) == instantOf("2050-04-03T23:00:00Z"));
}

TEST_CASE("TzifTimeZone applies the footer rule after the last transition")
{
  auto spec = newYorkLike();
  spec.footer = "EST5EDT,M3.2.0,M11.1.0";
  const auto zone = zoneOf(spec);

  CHECK(zone->offsetAt(instantOf("2040-07-01T16:00:00Z")) ==
        std::chrono::minutes{-240});
  CHECK(zone->offsetAt(instantOf("2040-01-15T12:00:00Z")) ==
        std::chrono::minutes{-300});
  CHECK(zone->toInstant(localAt(2040y / 7 / 1, 12 * 60)) ==
        instantOf("2040-07-01T16:00:00Z"));
  const auto skipped = zone->toInstant(localAt(2040y / 3 / 11, 2 * 60 + 30));
  REQUIRE_FALSE(skipped.has_value());
  CHECK(nacar::is(skipped.error(), nacar::time_errors::NONEXISTENT_LOCAL_TIME));
  const auto early = zone->toInstant(
      withAmbiguity(localAt(2040y / 11 / 4, 90), Ambiguity::earliest));
  const auto late = zone->toInstant(
      withAmbiguity(localAt(2040y / 11 / 4, 90), Ambiguity::latest));
  REQUIRE(early.has_value());
  REQUIRE(late.has_value());
  CHECK(*early == instantOf("2040-11-04T05:30:00Z"));
  CHECK(*late == instantOf("2040-11-04T06:30:00Z"));
}

TEST_CASE(
    "TzifTimeZone keeps the last transition's type when the footer is empty")
{
  const auto zone = zoneOf(newYorkLike());

  CHECK(zone->offsetAt(instantOf("2040-07-01T16:00:00Z")) ==
        std::chrono::minutes{-300});
}

TEST_CASE("TzifTimeZone with no transitions applies a fixed footer rule")
{
  auto spec = TzifSpec{};
  spec.types = {typeOf(
      TypeOfSpec{.utcOffsetSeconds = 0, .isDst = false, .designation = 0})};
  spec.footer = "IRST-3:30";
  const auto zone = zoneOf(spec);

  CHECK(zone->offsetAt(instantOf("2040-07-01T00:00:00Z")) ==
        std::chrono::minutes{210});
  CHECK(zone->startOfDay(2040y / 7 / 1) == instantOf("2040-06-30T20:30:00Z"));
}

TEST_CASE("TzifTimeZone applies a southern footer rule across the year end")
{
  auto spec = TzifSpec{};
  spec.types = {typeOf(TypeOfSpec{.utcOffsetSeconds = -14400,
                                  .isDst = false,
                                  .designation = 0})};
  spec.footer = "<-04>4<-03>,M9.1.6/24,M4.1.6/24";
  const auto zone = zoneOf(spec);

  CHECK(zone->offsetAt(instantOf("2041-01-01T02:30:00Z")) ==
        std::chrono::minutes{-180});
  CHECK(zone->dateOf(instantOf("2041-01-01T02:30:00Z")) ==
        CivilDate{2040y / 12 / 31});
  CHECK(minutesOfDay(zone->timeOf(instantOf("2041-01-01T02:30:00Z"))) ==
        std::chrono::minutes{23 * 60 + 30});
  CHECK(zone->offsetAt(instantOf("2040-07-15T12:00:00Z")) ==
        std::chrono::minutes{-240});
  CHECK(zone->startOfDay(2040y / 9 / 2) == instantOf("2040-09-02T04:00:00Z"));
}

TEST_CASE("a POSIX rule zone applies its daylight saving rule in every year")
{
  const auto rule = std::string{"EST5EDT,M3.2.0,M11.1.0"};
  const auto zone = TzifTimeZone::createFromRule("EST5EDT", rule);
  REQUIRE(zone.has_value());
  CHECK((*zone)->offsetAt(instantOf("2026-01-15T12:00:00Z")) ==
        std::chrono::minutes{-300});
  CHECK((*zone)->offsetAt(instantOf("2026-06-15T12:00:00Z")) ==
        std::chrono::minutes{-240});
  CHECK((*zone)->offsetAt(instantOf("2006-03-20T12:00:00Z")) ==
        std::chrono::minutes{-240});
  CHECK((*zone)->offsetAt(instantOf("2100-07-01T12:00:00Z")) ==
        std::chrono::minutes{-240});
  CHECK((*zone)->offsetAt(instantOf("1883-11-18T12:00:00Z")) ==
        std::chrono::minutes{-300});
}

TEST_CASE("a POSIX rule zone without daylight saving keeps one offset")
{
  const auto utc = TzifTimeZone::createFromRule("UTC+3", "UTC+3");
  REQUIRE(utc.has_value());
  CHECK((*utc)->offsetAt(instantOf("1883-11-18T12:00:00Z")) ==
        std::chrono::minutes{-180});
  CHECK((*utc)->offsetAt(instantOf("2100-07-01T12:00:00Z")) ==
        std::chrono::minutes{-180});
  const auto quoted =
      TzifTimeZone::createFromRule("<+0330>-3:30", "<+0330>-3:30");
  REQUIRE(quoted.has_value());
  CHECK((*quoted)->offsetAt(instantOf("2026-06-15T12:00:00Z")) ==
        std::chrono::minutes{210});
}

TEST_CASE("a POSIX rule zone reports the name it was created with")
{
  const auto zone = TzifTimeZone::createFromRule("UTC+3", "UTC+3");
  REQUIRE(zone.has_value());
  CHECK((*zone)->name() == "UTC+3");
}

TEST_CASE("a POSIX rule zone rejects text that is not a rule")
{
  const auto zone = TzifTimeZone::createFromRule("Foo", "Foo");
  REQUIRE_FALSE(zone.has_value());
  CHECK(nacar::is(zone.error(), nacar::time_errors::INVALID_TZ_RULE));
}
