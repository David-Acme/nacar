#include "base/locale/locale-icu.hxx"
#include "fake-icu.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::is;
using nacar::locale_errors::BACKEND_UNAVAILABLE;
using nacar::locale_errors::FORMAT_FAILED;
using nacar::test::armFakeIcu;
using nacar::test::FakeIcuFault;
using nacar::test::fakeIcuHandles;
using nacar::test::FakeIcuPlan;
using nacar::test::fakeIcuResolver;
using nacar::test::lastNumberLocale;

inline constexpr std::array<std::string_view, 19>
    ALL_SYMBOLS{"u_getVersion",
                "u_strToUTF8",
                "u_strFromUTF8",
                "udat_open",
                "udat_format",
                "udat_close",
                "udatpg_open",
                "udatpg_close",
                "udatpg_getBestPatternWithOptions",
                "unum_open",
                "unum_close",
                "unum_formatDecimal",
                "unum_setAttribute",
                "unum_setTextAttribute",
                "ulistfmt_openForType",
                "ulistfmt_close",
                "ulistfmt_format",
                "uloc_countAvailable",
                "uloc_getAvailable"};

nacar::LocaleFormatter fakeFormatter()
{
  auto backend =
      nacar::icu::openIcuBackend(fakeIcuResolver(""), fakeIcuHandles());
  REQUIRE(backend.has_value());
  return nacar::LocaleFormatter{std::move(*backend)};
}

enum class Probe : std::uint8_t
{
  date,
  number,
  currency,
  list
};

struct Case
{
  std::string_view symbol;
  std::int32_t call = 1;
  Probe probe = Probe::date;
  std::string_view text;
};

nacar::Result<std::string> runProbe(Probe probe)
{
  const auto formatter = fakeFormatter();
  const auto locale = nacar::Locale{.tag = "en-US"};
  if (probe == Probe::date) {
    return formatter.formatDateTime(nacar::DateTimeRequest{
        .locale = locale,
        .date = std::chrono::year_month_day{std::chrono::year{2026},
                                            std::chrono::January,
                                            std::chrono::day{1}},
        .time = nacar::CivilTime{},
        .skeleton = "yMd"});
  }
  if (probe == Probe::number) {
    return formatter.formatNumber(
        nacar::NumberRequest{.locale = locale,
                             .value = nacar::DecimalValue{.mantissa = 15,
                                                          .scale = 1},
                             .minFractionDigits = 0,
                             .maxFractionDigits = 2,
                             .grouping = true});
  }
  if (probe == Probe::currency) {
    const auto usd = nacar::findCurrency("USD");
    auto amount = nacar::Money{};
    amount.minor = 150;
    amount.currency = *usd;
    return formatter.formatMoney(
        nacar::MoneyRequest{.locale = locale, .amount = amount});
  }
  const auto items = std::vector<std::string>{"a", "b"};
  return formatter.formatList(
      nacar::ListRequest{.locale = locale, .items = items});
}
}

TEST_CASE("the fake ICU library names the backend by the version it reports")
{
  armFakeIcu(FakeIcuPlan{});
  auto backend =
      nacar::icu::openIcuBackend(fakeIcuResolver(""), fakeIcuHandles());
  REQUIRE(backend.has_value());
  CHECK((*backend)->name() == "icu 78.3");
  const auto formatter = nacar::LocaleFormatter{std::move(*backend)};
  CHECK(formatter.backendName() == "icu 78.3");
}

namespace
{
std::string numberLocaleFor(std::string_view tag)
{
  const auto formatter = fakeFormatter();
  const auto result = formatter.formatNumber(
      nacar::NumberRequest{.locale = nacar::Locale{.tag = std::string{tag}},
                           .value =
                               nacar::DecimalValue{.mantissa = 1, .scale = 0},
                           .minFractionDigits = 0,
                           .maxFractionDigits = 0,
                           .grouping = true});
  REQUIRE(result.has_value());
  return std::string{lastNumberLocale()};
}
}

TEST_CASE("a language that ICU has no data for opens the root locale")
{
  armFakeIcu(FakeIcuPlan{});
  CHECK(numberLocaleFor("xx-ZZ") == "root");
  CHECK(numberLocaleFor("und") == "root");
}

TEST_CASE("a language that ICU has data for keeps its own tag")
{
  armFakeIcu(FakeIcuPlan{});
  CHECK(numberLocaleFor("en-GB") == "en_GB");
  CHECK(numberLocaleFor("es-PE") == "es_PE");
  CHECK(numberLocaleFor("EN-US") == "EN_US");
}

TEST_CASE("every ICU symbol the backend binds is required")
{
  for (const auto name : ALL_SYMBOLS) {
    auto backend =
        nacar::icu::openIcuBackend(fakeIcuResolver(name), fakeIcuHandles());
    REQUIRE(!backend.has_value());
    CHECK(is(backend.error(), BACKEND_UNAVAILABLE));
  }
}

TEST_CASE("a failing ICU call is reported as a format failure")
{
  const auto cases = std::array{
      Case{.symbol = "u_strFromUTF8",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "u_strFromUTF8",
           .call = 2,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "udatpg_open",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "udatpg_getBestPatternWithOptions",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "udat_open", .call = 1, .probe = Probe::date, .text = ""},
      Case{.symbol = "udat_format",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "unum_open",
           .call = 1,
           .probe = Probe::number,
           .text = ""},
      Case{.symbol = "unum_formatDecimal",
           .call = 1,
           .probe = Probe::number,
           .text = ""},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::number,
           .text = ""},
      Case{.symbol = "u_strFromUTF8",
           .call = 1,
           .probe = Probe::currency,
           .text = ""},
      Case{.symbol = "unum_setTextAttribute",
           .call = 1,
           .probe = Probe::currency,
           .text = ""},
      Case{.symbol = "unum_formatDecimal",
           .call = 1,
           .probe = Probe::currency,
           .text = ""},
      Case{.symbol = "ulistfmt_openForType",
           .call = 1,
           .probe = Probe::list,
           .text = ""},
      Case{.symbol = "u_strFromUTF8",
           .call = 2,
           .probe = Probe::list,
           .text = ""},
      Case{.symbol = "ulistfmt_format",
           .call = 1,
           .probe = Probe::list,
           .text = ""},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::list,
           .text = ""},
  };
  for (const auto& test : cases) {
    armFakeIcu(FakeIcuPlan{.symbol = test.symbol,
                           .call = test.call,
                           .fault = FakeIcuFault::fail});
    const auto result = runProbe(test.probe);
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), FORMAT_FAILED));
  }
}

TEST_CASE("a buffer that ICU reports as too small is retried and succeeds")
{
  const auto cases = std::array{
      Case{.symbol = "udatpg_getBestPatternWithOptions",
           .call = 1,
           .probe = Probe::date,
           .text = "1/1/26"},
      Case{.symbol = "udat_format",
           .call = 1,
           .probe = Probe::date,
           .text = "1/1/26"},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::date,
           .text = "1/1/26"},
      Case{.symbol = "u_strFromUTF8",
           .call = 1,
           .probe = Probe::currency,
           .text = "1.5"},
      Case{.symbol = "unum_formatDecimal",
           .call = 1,
           .probe = Probe::number,
           .text = "1.5"},
      Case{.symbol = "ulistfmt_format",
           .call = 1,
           .probe = Probe::list,
           .text = "a and b"},
  };
  for (const auto& test : cases) {
    armFakeIcu(FakeIcuPlan{.symbol = test.symbol,
                           .call = test.call,
                           .fault = FakeIcuFault::overflow});
    const auto result = runProbe(test.probe);
    REQUIRE(result.has_value());
    CHECK(*result == test.text);
  }
}

TEST_CASE("a formatter with no fault formats each probe")
{
  armFakeIcu(FakeIcuPlan{});
  CHECK(runProbe(Probe::date).value_or("") == "1/1/26");
  CHECK(runProbe(Probe::number).value_or("") == "1.5");
  CHECK(runProbe(Probe::list).value_or("") == "a and b");
}

TEST_CASE("a full formatter cache drops its entries and keeps formatting")
{
  armFakeIcu(FakeIcuPlan{});
  const auto formatter = fakeFormatter();
  const auto locale = nacar::Locale{.tag = "en-US"};
  for (std::int32_t minimum = 0; minimum <= 18; ++minimum) {
    for (std::int32_t maximum = minimum; maximum <= 18; ++maximum) {
      const auto result = formatter.formatNumber(
          nacar::NumberRequest{.locale = locale,
                               .value = nacar::DecimalValue{.mantissa = 15,
                                                            .scale = 1},
                               .minFractionDigits = minimum,
                               .maxFractionDigits = maximum,
                               .grouping = true});
      REQUIRE(result.has_value());
    }
  }
  CHECK(
      formatter
          .formatNumber(
              nacar::NumberRequest{.locale = locale,
                                   .value = nacar::DecimalValue{.mantissa = 15,
                                                                .scale = 1},
                                   .minFractionDigits = 0,
                                   .maxFractionDigits = 2,
                                   .grouping = true})
          .value_or("") == "1.5");
}

TEST_CASE("an empty list needs no ICU call")
{
  armFakeIcu(FakeIcuPlan{});
  const auto formatter = fakeFormatter();
  const auto items = std::vector<std::string>{};
  CHECK(formatter
            .formatList(
                nacar::ListRequest{.locale = nacar::Locale{.tag = "en-US"},
                                   .items = items})
            .value_or("unexpected") == "");
}
