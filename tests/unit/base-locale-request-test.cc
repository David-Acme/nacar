#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace
{
using nacar::is;
using nacar::Locale;
using nacar::LocaleFormatter;
using nacar::Result;
using nacar::locale_errors::INVALID_CALENDAR_VALUE;
using nacar::locale_errors::INVALID_DECIMAL;
using nacar::locale_errors::INVALID_DIGITS;
using nacar::locale_errors::INVALID_IDENTIFIER;
using nacar::locale_errors::UNSUPPORTED_SKELETON;

Locale localeOf(std::string_view tag)
{
  const auto parsed = nacar::parseLocale(tag);
  REQUIRE(parsed.has_value());
  return *parsed;
}

std::string textOf(const Result<std::string>& text)
{
  REQUIRE(text.has_value());
  return *text;
}

LocaleFormatter invariant()
{
  return nacar::openInvariantLocaleFormatter();
}

nacar::Instant utc(std::chrono::sys_days day, std::chrono::minutes time)
{
  return nacar::Instant{std::chrono::sys_time<std::chrono::milliseconds>{day} +
                        time};
}

const std::chrono::sys_days DEC_15_2026 =
    std::chrono::sys_days{std::chrono::year{2026} / 12 / 15};
}

TEST_CASE("parseLocale canonicalizes language, script and region")
{
  CHECK(localeOf("en").tag == "en");
  CHECK(localeOf("pt_pt").tag == "pt-PT");
  CHECK(localeOf("sr_Latn_RS").tag == "sr-Latn-RS");
  CHECK(localeOf("es-419").tag == "es-419");
}

TEST_CASE("parseLocale rejects extensions, variants and malformed tags")
{
  for (const auto* tag : {"en-US-u-ca-buddhist", "de-u-co-phonebk",
                          "ca-ES-valencia", "en US", "", "e", "123", "en-"}) {
    const auto parsed = nacar::parseLocale(tag);
    REQUIRE(!parsed.has_value());
    CHECK(is(parsed.error(), INVALID_IDENTIFIER));
  }
}

TEST_CASE("a hand-built locale with a malformed tag fails every formatter")
{
  const auto bad = Locale{.tag = "en US"};
  const auto formatter = invariant();
  const auto number = formatter.formatNumber(
      nacar::NumberRequest{.locale = bad,
                           .value = {.mantissa = 1, .scale = 0}});
  REQUIRE(!number.has_value());
  CHECK(is(number.error(), INVALID_IDENTIFIER));
  const auto date = formatter.formatDateTime(
      nacar::DateTimeRequest{.locale = bad,
                             .date = std::chrono::year{2026} / 12 / 15,
                             .time = nacar::CivilTime{},
                             .skeleton = "yMd"});
  REQUIRE(!date.has_value());
  CHECK(is(date.error(), INVALID_IDENTIFIER));
}

TEST_CASE("skeletons with seconds, fractions or zone letters are rejected")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  for (const auto letter : std::string_view{"sSAzZvVOXx"}) {
    const auto skeleton = std::string{"yMd"} + letter;
    const auto rejected = formatter.formatDateTime(
        nacar::DateTimeRequest{.locale = locale,
                               .date = std::chrono::year{2026} / 12 / 15,
                               .time = nacar::CivilTime{},
                               .skeleton = skeleton});
    REQUIRE(!rejected.has_value());
    CHECK(is(rejected.error(), UNSUPPORTED_SKELETON));
  }
  const auto empty = formatter.formatDateTime(
      nacar::DateTimeRequest{.locale = locale,
                             .date = std::chrono::year{2026} / 12 / 15,
                             .time = nacar::CivilTime{},
                             .skeleton = ""});
  REQUIRE(!empty.has_value());
  CHECK(is(empty.error(), UNSUPPORTED_SKELETON));
  const auto spaced = formatter.formatDateTime(
      nacar::DateTimeRequest{.locale = locale,
                             .date = std::chrono::year{2026} / 12 / 15,
                             .time = nacar::CivilTime{},
                             .skeleton = "y M"});
  REQUIRE(!spaced.has_value());
  CHECK(is(spaced.error(), UNSUPPORTED_SKELETON));
}

TEST_CASE("a calendar value must be a real date from year 0000 to 9999")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  const auto check = [&locale, &formatter](std::chrono::year_month_day day,
                                           nacar::CivilTime time) {
    return formatter.formatDateTime(
        nacar::DateTimeRequest{.locale = locale,
                               .date = day,
                               .time = time,
                               .skeleton = "yMdHm"});
  };
  const auto noon = nacar::CivilTime{std::chrono::minutes{12 * 60}};
  const auto impossible = check(std::chrono::year{2026} / 2 / 30, noon);
  REQUIRE(!impossible.has_value());
  CHECK(is(impossible.error(), INVALID_CALENDAR_VALUE));
  const auto tooLate = check(std::chrono::year{10000} / 1 / 1, noon);
  REQUIRE(!tooLate.has_value());
  CHECK(is(tooLate.error(), INVALID_CALENDAR_VALUE));
  const auto negative = check(std::chrono::year{-1} / 12 / 31, noon);
  REQUIRE(!negative.has_value());
  CHECK(is(negative.error(), INVALID_CALENDAR_VALUE));
  const auto midnightHour =
      check(std::chrono::year{2026} / 12 / 15,
            nacar::CivilTime{std::chrono::minutes{24 * 60}});
  REQUIRE(!midnightHour.has_value());
  CHECK(is(midnightHour.error(), INVALID_CALENDAR_VALUE));
  CHECK(textOf(check(std::chrono::year{0} / 1 / 1, noon)) ==
        "0000-01-01 12:00");
  CHECK(textOf(check(std::chrono::year{9999} / 12 / 31, noon)) ==
        "9999-12-31 12:00");
}

TEST_CASE("digit counts must satisfy zero up to eighteen in order")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  const auto rejects = [&locale, &formatter](std::int32_t minimum,
                                             std::int32_t maximum) {
    return formatter.formatNumber(
        nacar::NumberRequest{.locale = locale,
                             .value = {.mantissa = 1, .scale = 0},
                             .minFractionDigits = minimum,
                             .maxFractionDigits = maximum});
  };
  for (const auto& [minimum, maximum] :
       {std::pair{2, 1}, std::pair{-1, 2}, std::pair{0, 19}}) {
    const auto rejected = rejects(minimum, maximum);
    REQUIRE(!rejected.has_value());
    CHECK(is(rejected.error(), INVALID_DIGITS));
  }
  CHECK(textOf(rejects(0, 18)) == "1");
}

TEST_CASE("a decimal scale must be from zero to eighteen")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  for (const auto scale : {-1, 19}) {
    const auto rejected = formatter.formatNumber(
        nacar::NumberRequest{.locale = locale,
                             .value = {.mantissa = 1, .scale = scale}});
    REQUIRE(!rejected.has_value());
    CHECK(is(rejected.error(), INVALID_DECIMAL));
  }
}

TEST_CASE("an instant is formatted with the wall clock of its zone")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  const auto behind = nacar::test::FixedZone{std::chrono::hours{-5}};
  const auto ahead = nacar::test::FixedZone{std::chrono::minutes{5 * 60 + 45}};
  const auto plusOne = nacar::test::FixedZone{std::chrono::hours{1}};
  const auto utcZone = nacar::test::FixedZone{std::chrono::minutes{0}};
  CHECK(textOf(formatter.formatInstant(
            nacar::InstantRequest{.locale = locale,
                                  .zone = behind,
                                  .instant =
                                      utc(DEC_15_2026,
                                          std::chrono::minutes{2 * 60 + 30}),
                                  .skeleton = "yMdHm"})) == "2026-12-14 21:30");
  CHECK(textOf(formatter.formatInstant(
            nacar::InstantRequest{.locale = locale,
                                  .zone = ahead,
                                  .instant =
                                      utc(DEC_15_2026,
                                          std::chrono::minutes{20 * 60 + 0}),
                                  .skeleton = "yMdHm"})) == "2026-12-16 01:45");
  CHECK(textOf(formatter.formatInstant(
            nacar::InstantRequest{.locale = locale,
                                  .zone = utcZone,
                                  .instant =
                                      utc(DEC_15_2026,
                                          std::chrono::minutes{2 * 60 + 30}),
                                  .skeleton = "yMdHm"})) == "2026-12-15 02:30");
  CHECK(textOf(formatter.formatInstant(nacar::InstantRequest{
            .locale = locale,
            .zone = plusOne,
            .instant =
                utc(std::chrono::sys_days{std::chrono::year{2028} / 2 / 29},
                    std::chrono::minutes{23 * 60 + 30}),
            .skeleton = "yMdHm"})) == "2028-03-01 00:30");
  CHECK(textOf(formatter.formatInstant(nacar::InstantRequest{
            .locale = locale,
            .zone = plusOne,
            .instant =
                utc(std::chrono::sys_days{std::chrono::year{2026} / 12 / 31},
                    std::chrono::minutes{23 * 60 + 30}),
            .skeleton = "yMdHm"})) == "2027-01-01 00:30");
}

TEST_CASE("an instant with seconds or zone letters in its skeleton is rejected")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  const auto zone = nacar::test::FixedZone{std::chrono::hours{0}};
  for (const auto* skeleton : {"yMdHms", "yMdHmz", "yMdHmV"}) {
    const auto rejected = formatter.formatInstant(
        nacar::InstantRequest{.locale = locale,
                              .zone = zone,
                              .instant = utc(DEC_15_2026,
                                             std::chrono::minutes{0 * 60 + 0}),
                              .skeleton = skeleton});
    REQUIRE(!rejected.has_value());
    CHECK(is(rejected.error(), UNSUPPORTED_SKELETON));
  }
}

TEST_CASE("an instant whose local date leaves years 0000 to 9999 is rejected")
{
  const auto locale = localeOf("en");
  const auto formatter = invariant();
  const auto ahead = nacar::test::FixedZone{std::chrono::hours{1}};
  const auto behind = nacar::test::FixedZone{std::chrono::hours{-1}};
  const auto late = formatter.formatInstant(nacar::InstantRequest{
      .locale = locale,
      .zone = ahead,
      .instant = utc(std::chrono::sys_days{std::chrono::year{9999} / 12 / 31},
                     std::chrono::minutes{23 * 60 + 30}),
      .skeleton = "yMd"});
  REQUIRE(!late.has_value());
  CHECK(is(late.error(), INVALID_CALENDAR_VALUE));
  const auto early = formatter.formatInstant(
      nacar::InstantRequest{.locale = locale,
                            .zone = behind,
                            .instant =
                                utc(std::chrono::sys_days{std::chrono::year{0} /
                                                          1 / 1},
                                    std::chrono::minutes{0 * 60 + 30}),
                            .skeleton = "yMd"});
  REQUIRE(!early.has_value());
  CHECK(is(early.error(), INVALID_CALENDAR_VALUE));
}
