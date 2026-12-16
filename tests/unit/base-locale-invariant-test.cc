#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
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
using nacar::is;
using nacar::ListRequest;
using nacar::ListStyle;
using nacar::Locale;
using nacar::MoneyRequest;
using nacar::NumberRequest;
using nacar::Result;
using nacar::locale_errors::UNROUNDED_VALUE;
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

Result<std::string> invariantNumber(const NumberRequest& request)
{
  return nacar::openInvariantLocaleFormatter().formatNumber(request);
}

Result<std::string> invariantPercent(const NumberRequest& request)
{
  return nacar::openInvariantLocaleFormatter().formatPercent(request);
}

Result<std::string> invariantMoney(const MoneyRequest& request)
{
  return nacar::openInvariantLocaleFormatter().formatMoney(request);
}

Result<std::string> invariantList(const ListRequest& request)
{
  return nacar::openInvariantLocaleFormatter().formatList(request);
}
}

TEST_CASE("the invariant backend is named invariant")
{
  CHECK(nacar::openInvariantLocaleFormatter().backendName() == "invariant");
}

TEST_CASE("invariant dates are ISO and ignore the locale")
{
  const auto german = localeOf("de-DE");
  const auto arabic = localeOf("ar-EG");
  const auto day = std::chrono::year{2026} / 12 / 15;
  const auto formatter = nacar::openInvariantLocaleFormatter();
  CHECK(textOf(formatter.formatDateTime(
            DateTimeRequest{.locale = german,
                            .date = day,
                            .time = nacar::CivilTime{},
                            .skeleton = "yMMMd"})) == "2026-12-15");
  CHECK(textOf(formatter.formatDateTime(
            DateTimeRequest{.locale = arabic,
                            .date = day,
                            .time = nacar::CivilTime{},
                            .skeleton = "yMMMd"})) == "2026-12-15");
}

TEST_CASE("invariant dates pad the year to four digits")
{
  const auto locale = localeOf("en");
  CHECK(textOf(nacar::openInvariantLocaleFormatter().formatDateTime(
            DateTimeRequest{.locale = locale,
                            .date = std::chrono::year{7} / 1 / 2,
                            .time = nacar::CivilTime{},
                            .skeleton = "yMd"})) == "0007-01-02");
}

TEST_CASE("invariant date and time combine with a space and a 24-hour clock")
{
  const auto locale = localeOf("en");
  const auto formatter = nacar::openInvariantLocaleFormatter();
  const auto day = std::chrono::year{2026} / 12 / 15;
  const auto clock = nacar::CivilTime{std::chrono::minutes{9 * 60 + 5}};
  CHECK(textOf(formatter.formatDateTime(
            DateTimeRequest{.locale = locale,
                            .date = day,
                            .time = clock,
                            .skeleton = "yMdHm"})) == "2026-12-15 09:05");
  CHECK(textOf(formatter.formatDateTime(DateTimeRequest{.locale = locale,
                                                        .date = day,
                                                        .time = clock,
                                                        .skeleton = "Hm"})) ==
        "09:05");
}

TEST_CASE("invariant numbers group with commas and keep every digit")
{
  const auto locale = localeOf("en-US");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 1234567891, .scale = 3},
                          .maxFractionDigits = 3})) == "1,234,567.891");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = -123400, .scale = 2},
                          .minFractionDigits = 2,
                          .maxFractionDigits = 2})) == "-1,234.00");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 150, .scale = 2},
                          .minFractionDigits = 2,
                          .maxFractionDigits = 2})) == "1.50");
  CHECK(textOf(
            invariantNumber(NumberRequest{.locale = locale,
                                          .value = {.mantissa = 15, .scale = 1},
                                          .maxFractionDigits = 2})) == "1.5");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 0, .scale = 0}})) == "0");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 9007199254740993,
                                    .scale = 0}})) == "9,007,199,254,740,993");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {std::numeric_limits<std::int64_t>::max(),
                                    0}})) == "9,223,372,036,854,775,807");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {std::numeric_limits<std::int64_t>::min(),
                                    0}})) == "-9,223,372,036,854,775,808");
}

TEST_CASE("invariant numbers without grouping write the plain digits")
{
  const auto locale = localeOf("en");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 1234567891, .scale = 3},
                          .maxFractionDigits = 3,
                          .grouping = false})) == "1234567.891");
}

TEST_CASE("invariant numbers refuse to round")
{
  const auto locale = localeOf("en");
  const auto refused =
      invariantNumber(NumberRequest{.locale = locale,
                                    .value = {.mantissa = 1234, .scale = 3},
                                    .maxFractionDigits = 2});
  REQUIRE(!refused.has_value());
  CHECK(is(refused.error(), UNROUNDED_VALUE));
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 1234500, .scale = 3},
                          .maxFractionDigits = 2})) == "1,234.5");
}

TEST_CASE("invariant percent multiplies by one hundred")
{
  const auto locale = localeOf("es-PE");
  CHECK(textOf(invariantPercent(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 2534, .scale = 4},
                          .maxFractionDigits = 2})) == "25.34%");
  CHECK(textOf(invariantPercent(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 5, .scale = 0}})) == "500%");
  CHECK(textOf(invariantPercent(
            NumberRequest{.locale = locale,
                          .value = {.mantissa = 1, .scale = 1}})) == "10%");
  const auto refused = invariantPercent(
      NumberRequest{.locale = locale, .value = {.mantissa = 2534, .scale = 4}});
  REQUIRE(!refused.has_value());
  CHECK(is(refused.error(), UNROUNDED_VALUE));
}

TEST_CASE("invariant money writes the code and uses the table's minor units")
{
  const auto locale = localeOf("en");
  CHECK(textOf(invariantMoney(
            MoneyRequest{.locale = locale,
                         .amount = moneyOf(123450, nacar::currencies::PEN)})) ==
        "PEN 1,234.50");
  CHECK(textOf(invariantMoney(
            MoneyRequest{.locale = locale,
                         .amount = moneyOf(1235, nacar::currencies::JPY)})) ==
        "JPY 1,235");
  CHECK(
      textOf(invariantMoney(
          MoneyRequest{.locale = locale,
                       .amount = moneyOf(1234567, nacar::currencies::BHD)})) ==
      "BHD 1,234.567");
  CHECK(textOf(invariantMoney(
            MoneyRequest{.locale = locale,
                         .amount = moneyOf(12345, nacar::currencies::CLF)})) ==
        "CLF 1.2345");
  CHECK(textOf(invariantMoney(
            MoneyRequest{.locale = locale,
                         .amount = moneyOf(-5, nacar::currencies::PEN)})) ==
        "PEN -0.05");
}

TEST_CASE("invariant money takes minor units from the currency table")
{
  const auto locale = localeOf("en");
  const auto wrongDigits = nacar::Currency{.code = "JPY", .minorUnits = 2};
  CHECK(textOf(invariantMoney(
            MoneyRequest{.locale = locale,
                         .amount = moneyOf(1235, wrongDigits)})) ==
        "JPY 1,235");
}

TEST_CASE("invariant money rejects a currency outside the table")
{
  const auto locale = localeOf("en");
  const auto unknown = nacar::Currency{.code = "XYZ", .minorUnits = 2};
  const auto rejected = invariantMoney(
      MoneyRequest{.locale = locale, .amount = moneyOf(100, unknown)});
  REQUIRE(!rejected.has_value());
  CHECK(is(rejected.error(), nacar::money_errors::UNKNOWN_CURRENCY));
}

TEST_CASE("invariant lists join items with commas and English words")
{
  const auto locale = localeOf("en");
  const auto three = std::vector<std::string>{"Ana", "Luis", "Marta"};
  const auto two = std::vector<std::string>{"Ana", "Luis"};
  const auto one = std::vector<std::string>{"Ana"};
  const auto none = std::vector<std::string>{};
  CHECK(textOf(invariantList(ListRequest{.locale = locale, .items = three})) ==
        "Ana, Luis, and Marta");
  CHECK(textOf(invariantList(ListRequest{.locale = locale, .items = two})) ==
        "Ana and Luis");
  CHECK(textOf(invariantList(ListRequest{.locale = locale,
                                         .items = three,
                                         .style = ListStyle::disjunction})) ==
        "Ana, Luis, or Marta");
  CHECK(textOf(invariantList(ListRequest{.locale = locale,
                                         .items = two,
                                         .style = ListStyle::disjunction})) ==
        "Ana or Luis");
  CHECK(textOf(invariantList(ListRequest{.locale = locale,
                                         .items = three,
                                         .style = ListStyle::unit})) ==
        "Ana, Luis, Marta");
  CHECK(textOf(invariantList(ListRequest{.locale = locale, .items = one})) ==
        "Ana");
  CHECK(textOf(invariantList(ListRequest{.locale = locale, .items = none}))
            .empty());
}

TEST_CASE("invariant output does not change with the locale")
{
  const auto english = localeOf("en");
  const auto spanish = localeOf("es-PE");
  CHECK(textOf(invariantNumber(
            NumberRequest{.locale = english,
                          .value = {.mantissa = 1234, .scale = 0}})) ==
        textOf(invariantNumber(
            NumberRequest{.locale = spanish,
                          .value = {.mantissa = 1234, .scale = 0}})));
}

TEST_CASE("invariant formatting rejects an unsupported skeleton")
{
  const auto locale = localeOf("en");
  const auto rejected = nacar::openInvariantLocaleFormatter().formatDateTime(
      DateTimeRequest{.locale = locale,
                      .date = std::chrono::year{2026} / 12 / 15,
                      .time = nacar::CivilTime{},
                      .skeleton = "hms"});
  REQUIRE(!rejected.has_value());
  CHECK(is(rejected.error(), UNSUPPORTED_SKELETON));
}

TEST_CASE("invariant numbers pad the fraction up to the minimum digits")
{
  CHECK(textOf(
            invariantNumber(NumberRequest{.locale = localeOf("en"),
                                          .value = {.mantissa = 15, .scale = 1},
                                          .minFractionDigits = 2,
                                          .maxFractionDigits = 2})) == "1.50");
}

TEST_CASE("invariant percent refuses a value that does not fit in 64 bits")
{
  const auto formatter = nacar::openInvariantLocaleFormatter();
  const auto refused = formatter.formatPercent(
      NumberRequest{.locale = localeOf("en"),
                    .value = {.mantissa =
                                  std::numeric_limits<std::int64_t>::max(),
                              .scale = 0}});
  REQUIRE(!refused.has_value());
  CHECK(is(refused.error(), nacar::locale_errors::FORMAT_FAILED));
}

TEST_CASE("invariant percent refuses a percent with more digits than asked")
{
  const auto formatter = nacar::openInvariantLocaleFormatter();
  const auto refused = formatter.formatPercent(
      NumberRequest{.locale = localeOf("en"),
                    .value = {.mantissa = 12345, .scale = 5},
                    .maxFractionDigits = 2});
  REQUIRE(!refused.has_value());
  CHECK(is(refused.error(), UNROUNDED_VALUE));
}

TEST_CASE("a formatter can be move-assigned")
{
  auto first = nacar::openInvariantLocaleFormatter();
  auto second = nacar::openInvariantLocaleFormatter();
  second = std::move(first);
  CHECK(second.backendName() == "invariant");
}
