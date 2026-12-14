#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string_view>

using namespace std::chrono_literals;

TEST_CASE("parseCivilDate accepts a leap day")
{
  const auto date = nacar::parseCivilDate("2028-02-29");

  REQUIRE(date.has_value());
  CHECK(*date == 2028y / 2 / 29);
}

TEST_CASE("parseCivilDate rejects malformed and impossible dates")
{
  const auto text = GENERATE(as<std::string_view>{}, "2027-02-29", "2027-13-01",
                             "2027-1-01", "+027-01-01", "2027-01-01T", "");

  const auto date = nacar::parseCivilDate(text);

  REQUIRE_FALSE(date.has_value());
  CHECK(nacar::is(date.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("formatCivilDate round-trips and nextDay crosses the year")
{
  const auto date = 2026y / 12 / 31;

  CHECK(nacar::parseCivilDate(nacar::formatCivilDate(date)) == date);
  CHECK(nacar::nextDay(date) == 2027y / 1 / 1);
}

TEST_CASE("parseCivilDate rejects a sign or a space inside a field")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "-202-01-01", "2026--1-01", "2026-01--1",
               "+202-01-01", " 026-01-01", "2026-0 -01");

  const auto date = nacar::parseCivilDate(text);

  REQUIRE_FALSE(date.has_value());
  CHECK(nacar::is(date.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("parseCivilDate rejects a non-digit in any field")
{
  const auto text = GENERATE(as<std::string_view>{}, "20x6-01-01", "2026-1x-01",
                             "2026-01-0x");

  const auto date = nacar::parseCivilDate(text);

  REQUIRE_FALSE(date.has_value());
  CHECK(nacar::is(date.error(), nacar::time_errors::INVALID_DATE));
}

TEST_CASE("parseCivilDate rejects a wrong separator")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "2026/12-01", "2026-12/01");

  const auto date = nacar::parseCivilDate(text);

  REQUIRE_FALSE(date.has_value());
  CHECK(nacar::is(date.error(), nacar::time_errors::INVALID_DATE));
}
