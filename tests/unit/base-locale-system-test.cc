#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
nacar::Money moneyOf(std::int64_t minor, nacar::Currency currency)
{
  auto amount = nacar::Money{};
  amount.minor = minor;
  amount.currency = currency;
  return amount;
}

using nacar::DateTimeRequest;
using nacar::InstantRequest;
using nacar::is;
using nacar::ListRequest;
using nacar::ListStyle;
using nacar::Locale;
using nacar::LocaleFormatter;
using nacar::MoneyRequest;
using nacar::NumberRequest;
using nacar::Result;
using nacar::locale_errors::INVALID_IDENTIFIER;

inline constexpr int SKIP_EXIT_CODE = 77;

bool systemLocaleRequired()
{
  const auto* value = std::getenv("NACAR_REQUIRE_SYSTEM_LOCALE");
  return value != nullptr && std::string_view{value} == "1";
}

LocaleFormatter systemFormatter()
{
  auto formatter = nacar::openSystemLocaleFormatter();
  if (!formatter && !systemLocaleRequired()) {
    static_cast<void>(std::fputs(
        "nacar-test-base-locale-system: no system ICU, test skipped\n",
        stderr));
    std::quick_exit(SKIP_EXIT_CODE);
  }
  REQUIRE(formatter.has_value());
  return std::move(*formatter);
}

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

bool containsAsciiDigit(std::string_view text)
{
  for (const auto value : text) {
    if (value >= '0' && value <= '9') {
      return true;
    }
  }
  return false;
}

struct NumberCase
{
  std::string_view tag;
  nacar::DecimalValue value{};
  std::int32_t minimum = 0;
  std::int32_t maximum = 0;
};

std::string formatNumberIn(const NumberCase& input)
{
  const auto locale = localeOf(input.tag);
  return textOf(systemFormatter().formatNumber(
      NumberRequest{.locale = locale,
                    .value = input.value,
                    .minFractionDigits = input.minimum,
                    .maxFractionDigits = input.maximum}));
}
}

TEST_CASE("the system formatter names its ICU version")
{
  const auto formatter = systemFormatter();
  const auto name = std::string{formatter.backendName()};
  REQUIRE(name.starts_with("icu "));
  REQUIRE(name.size() > 4);
  CHECK(name[4] >= '0');
  CHECK(name[4] <= '9');
}

TEST_CASE("the system formatter writes an English date with a month name")
{
  const auto locale = localeOf("en-US");
  const auto text = systemFormatter().formatDateTime(
      DateTimeRequest{.locale = locale,
                      .date = std::chrono::year{2026} / 12 / 15,
                      .time = nacar::CivilTime{},
                      .skeleton = "yMMMd"});
  const auto value = textOf(text);
  CHECK(value.find("Dec") != std::string::npos);
  CHECK(value.find("15") != std::string::npos);
  CHECK(value.find("2026") != std::string::npos);
}

TEST_CASE("an instant shows the wall clock of its zone, not a shifted one")
{
  const auto locale = localeOf("en");
  const auto zone = nacar::test::FixedZone{std::chrono::hours{-5}};
  const auto text = systemFormatter().formatInstant(
      InstantRequest{.locale = locale,
                     .zone = zone,
                     .instant = nacar::Instant{std::chrono::sys_days{
                                    std::chrono::year{2026} / 12 / 15}} +
                                std::chrono::minutes{2 * 60 + 30},
                     .skeleton = "yMdHm"});
  const auto value = textOf(text);
  CHECK(value.find("14") != std::string::npos);
  CHECK(value.find("21:30") != std::string::npos);
}

TEST_CASE("a time-only skeleton uses the 24-hour clock")
{
  const auto locale = localeOf("en");
  const auto zone = nacar::test::FixedZone{std::chrono::hours{-5}};
  const auto text = systemFormatter().formatInstant(
      InstantRequest{.locale = locale,
                     .zone = zone,
                     .instant = nacar::Instant{std::chrono::sys_days{
                                    std::chrono::year{2026} / 12 / 15}} +
                                std::chrono::minutes{2 * 60 + 30},
                     .skeleton = "Hm"});
  CHECK(textOf(text) == "21:30");
}

TEST_CASE("hi-IN groups thousands in the Indian style")
{
  CHECK(formatNumberIn({.tag = "hi-IN",
                        .value = {.mantissa = 1234567, .scale = 0},
                        .minimum = 0,
                        .maximum = 0}) == "12,34,567");
}

TEST_CASE("ar-EG writes Arabic-Indic digits")
{
  const auto text = formatNumberIn({.tag = "ar-EG",
                                    .value = {.mantissa = 1234, .scale = 0},
                                    .minimum = 0,
                                    .maximum = 0});
  CHECK(text.find("\xD9\xA1") != std::string::npos);
  CHECK(!containsAsciiDigit(text));
}

TEST_CASE("de-DE uses a comma as the decimal separator")
{
  CHECK(formatNumberIn({.tag = "de-DE",
                        .value = {.mantissa = 12345, .scale = 1},
                        .minimum = 1,
                        .maximum = 1}) == "1.234,5");
}

TEST_CASE("money uses the table's minor units with the locale's separators")
{
  const auto locale = localeOf("de-DE");
  const auto formatter = systemFormatter();
  const auto euro = textOf(formatter.formatMoney(
      MoneyRequest{.locale = locale,
                   .amount = moneyOf(1005, nacar::currencies::EUR)}));
  CHECK(euro.find("10,05") != std::string::npos);
  const auto yen = textOf(formatter.formatMoney(
      MoneyRequest{.locale = locale,
                   .amount = moneyOf(1235, nacar::currencies::JPY)}));
  CHECK(yen.find("1.235") != std::string::npos);
  CHECK(yen.find(',') == std::string::npos);
  const auto dinar = textOf(formatter.formatMoney(
      MoneyRequest{.locale = locale,
                   .amount = moneyOf(1234567, nacar::currencies::BHD)}));
  CHECK(dinar.find("1.234,567") != std::string::npos);
}

TEST_CASE("money takes minor units from the table, not from the caller")
{
  const auto locale = localeOf("en-US");
  const auto wrong = nacar::Currency{.code = "JPY", .minorUnits = 2};
  CHECK(textOf(
            systemFormatter().formatMoney(
                MoneyRequest{.locale = locale, .amount = moneyOf(1235, wrong)}))
            .find('.') == std::string::npos);
}

TEST_CASE("a currency outside the table is rejected before ICU is called")
{
  const auto locale = localeOf("en-US");
  const auto unknown = nacar::Currency{.code = "XYZ", .minorUnits = 2};
  const auto rejected = systemFormatter().formatMoney(
      MoneyRequest{.locale = locale, .amount = moneyOf(100, unknown)});
  REQUIRE(!rejected.has_value());
  CHECK(is(rejected.error(), nacar::money_errors::UNKNOWN_CURRENCY));
}

TEST_CASE("half-even rounding breaks ties to the even digit")
{
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = 25, .scale = 1},
                        .minimum = 0,
                        .maximum = 0}) == "2");
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = 35, .scale = 1},
                        .minimum = 0,
                        .maximum = 0}) == "4");
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = -25, .scale = 1},
                        .minimum = 0,
                        .maximum = 0}) == "-2");
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = 125, .scale = 3},
                        .minimum = 0,
                        .maximum = 2}) == "0.12");
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = 1234565, .scale = 3},
                        .minimum = 0,
                        .maximum = 2}) == "1,234.56");
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = 1234575, .scale = 3},
                        .minimum = 0,
                        .maximum = 2}) == "1,234.58");
}

TEST_CASE("exact decimals keep every digit beyond the precision of a double")
{
  CHECK(formatNumberIn({.tag = "en-US",
                        .value = {.mantissa = 9007199254740993, .scale = 0},
                        .minimum = 0,
                        .maximum = 0}) == "9,007,199,254,740,993");
  CHECK(formatNumberIn(
            {.tag = "en-US",
             .value = {.mantissa = std::numeric_limits<std::int64_t>::max(),
                       .scale = 2},
             .minimum = 2,
             .maximum = 2}) == "92,233,720,368,547,758.07");
  CHECK(formatNumberIn(
            {.tag = "en-US",
             .value = {.mantissa = std::numeric_limits<std::int64_t>::min(),
                       .scale = 0},
             .minimum = 0,
             .maximum = 0}) == "-9,223,372,036,854,775,808");
}

TEST_CASE("percent scales by one hundred and keeps the digits")
{
  const auto locale = localeOf("en-US");
  const auto text = textOf(systemFormatter().formatPercent(
      NumberRequest{.locale = locale,
                    .value = {.mantissa = 2534, .scale = 4},
                    .minFractionDigits = 0,
                    .maxFractionDigits = 2}));
  CHECK(text.find("25.34") != std::string::npos);
  CHECK(text.find('%') != std::string::npos);
}

TEST_CASE("lists keep the item order and the English conjunction")
{
  const auto locale = localeOf("en");
  const auto items = std::vector<std::string>{"Ana", "Luis", "Marta"};
  const auto text = textOf(systemFormatter().formatList(
      ListRequest{.locale = locale, .items = items}));
  const auto ana = text.find("Ana");
  const auto luis = text.find("Luis");
  const auto marta = text.find("Marta");
  REQUIRE(ana != std::string::npos);
  REQUIRE(luis != std::string::npos);
  REQUIRE(marta != std::string::npos);
  CHECK(ana < luis);
  CHECK(luis < marta);
  CHECK(text.find("and") != std::string::npos);
}

TEST_CASE("lists keep the item order and the Spanish conjunction")
{
  const auto locale = localeOf("es-PE");
  const auto items = std::vector<std::string>{"Ana", "Luis", "Marta"};
  const auto text = textOf(systemFormatter().formatList(
      ListRequest{.locale = locale, .items = items, .style = ListStyle::unit}));
  CHECK(text.find("Ana") < text.find("Luis"));
  CHECK(text.find("Luis") < text.find("Marta"));
  const auto conjunction = textOf(systemFormatter().formatList(
      ListRequest{.locale = locale, .items = items}));
  CHECK(conjunction.find(" y ") != std::string::npos);
}

TEST_CASE("an unknown but well-formed locale falls back to the root data")
{
  CHECK(formatNumberIn({.tag = "xx-ZZ",
                        .value = {.mantissa = 1234, .scale = 0},
                        .minimum = 0,
                        .maximum = 0}) == "1,234");
}

TEST_CASE("a cached formatter gives the same text and keeps skeletons apart")
{
  const auto locale = localeOf("en-US");
  const auto formatter = systemFormatter();
  const auto day = std::chrono::year{2026} / 12 / 15;
  const auto request = [&locale, day](std::string_view skeleton) {
    return DateTimeRequest{.locale = locale,
                           .date = day,
                           .time = nacar::CivilTime{},
                           .skeleton = skeleton};
  };
  const auto abbreviated = textOf(formatter.formatDateTime(request("yMMM")));
  const auto full = textOf(formatter.formatDateTime(request("yMMMM")));
  CHECK(abbreviated.find("Dec") != std::string::npos);
  CHECK(full.find("December") != std::string::npos);
  CHECK(textOf(formatter.formatDateTime(request("yMMM"))) == abbreviated);
  CHECK(textOf(formatter.formatDateTime(request("yMMMM"))) == full);
}

TEST_CASE("the system formatter rejects a malformed locale tag")
{
  const auto bad = Locale{.tag = "en US"};
  const auto rejected = systemFormatter().formatNumber(
      NumberRequest{.locale = bad, .value = {.mantissa = 1, .scale = 0}});
  REQUIRE(!rejected.has_value());
  CHECK(is(rejected.error(), INVALID_IDENTIFIER));
}

TEST_CASE("a cached formatter keeps digit counts and list styles apart")
{
  const auto locale = localeOf("en-US");
  const auto formatter = systemFormatter();
  const auto value = nacar::DecimalValue{.mantissa = 12345, .scale = 1};
  const auto whole =
      textOf(formatter.formatNumber(NumberRequest{.locale = locale,
                                                  .value = value,
                                                  .minFractionDigits = 0,
                                                  .maxFractionDigits = 0}));
  const auto tenths =
      textOf(formatter.formatNumber(NumberRequest{.locale = locale,
                                                  .value = value,
                                                  .minFractionDigits = 1,
                                                  .maxFractionDigits = 1}));
  CHECK(whole == "1,234");
  CHECK(tenths == "1,234.5");
  const auto items = std::vector<std::string>{"Ana", "Luis", "Marta"};
  const auto conjunction = textOf(
      formatter.formatList(ListRequest{.locale = locale, .items = items}));
  const auto unit = textOf(formatter.formatList(
      ListRequest{.locale = locale, .items = items, .style = ListStyle::unit}));
  CHECK(conjunction.find("and") != std::string::npos);
  CHECK(unit.find("and") == std::string::npos);
}
