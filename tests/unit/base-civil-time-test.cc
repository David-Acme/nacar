#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr int MINUTES_PER_DAY = 24 * 60;

std::string formatted(nacar::CivilTime time)
{
  const auto text = nacar::formatCivilTime(time);
  REQUIRE(text.has_value());
  return *text;
}
}

TEST_CASE("parseCivilTime accepts the first and last minute of the day")
{
  const auto first = nacar::parseCivilTime("00:00");
  const auto last = nacar::parseCivilTime("23:59");

  REQUIRE(first.has_value());
  REQUIRE(last.has_value());
  CHECK(first->hours() == std::chrono::hours{0});
  CHECK(first->minutes() == std::chrono::minutes{0});
  CHECK(last->hours() == std::chrono::hours{23});
  CHECK(last->minutes() == std::chrono::minutes{59});
}

TEST_CASE("parseCivilTime rejects malformed and impossible times")
{
  const auto text = GENERATE(as<std::string_view>{}, "24:00", "12:60", "23:60",
                             "99:99", "1:00", "12:00:00", " 12:00", "12:00 ",
                             "", "12-00", "12;00", "12:0a", "1a:00", "-1:00",
                             "+1:00", "12: 0", "\xEF\xBC\x91\xEF\xBC\x92:00");

  const auto time = nacar::parseCivilTime(text);

  REQUIRE_FALSE(time.has_value());
  CHECK(nacar::is(time.error(), nacar::time_errors::INVALID_TIME));
}

TEST_CASE("formatCivilTime writes two digits for hours and minutes")
{
  CHECK(formatted(nacar::CivilTime{std::chrono::minutes{0}}) == "00:00");
  CHECK(formatted(nacar::CivilTime{std::chrono::minutes{9 * 60 + 5}}) ==
        "09:05");
  CHECK(formatted(nacar::CivilTime{std::chrono::minutes{23 * 60 + 59}}) ==
        "23:59");
}

TEST_CASE("parseCivilTime and formatCivilTime round-trip every minute of a day")
{
  for (auto minute = 0; minute < MINUTES_PER_DAY; ++minute) {
    const auto time = nacar::CivilTime{std::chrono::minutes{minute}};

    const auto parsed = nacar::parseCivilTime(formatted(time));

    REQUIRE(parsed.has_value());
    REQUIRE(parsed->hours() == time.hours());
    REQUIRE(parsed->minutes() == time.minutes());
  }
}

TEST_CASE("formatCivilTime rejects a negative time")
{
  const auto minutes = GENERATE(as<long>{}, -1L, -MINUTES_PER_DAY);

  const auto text =
      nacar::formatCivilTime(nacar::CivilTime{std::chrono::minutes{minutes}});

  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), nacar::time_errors::INVALID_TIME));
}

TEST_CASE("formatCivilTime rejects 24:00 and any later time")
{
  const auto minutes = GENERATE(as<long>{}, MINUTES_PER_DAY,
                                MINUTES_PER_DAY + 1, 25L * 60, 1000000L);

  const auto text =
      nacar::formatCivilTime(nacar::CivilTime{std::chrono::minutes{minutes}});

  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), nacar::time_errors::INVALID_TIME));
}
