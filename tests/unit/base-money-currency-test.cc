#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <string_view>

namespace
{
struct ExpectedCurrency
{
  std::string_view code;
  std::int32_t minorUnits;
};

constexpr auto ISO_4217_MINOR_UNITS = std::array<ExpectedCurrency, 33>{{
    {.code = "ARS", .minorUnits = 2}, {.code = "BHD", .minorUnits = 3},
    {.code = "BOB", .minorUnits = 2}, {.code = "BRL", .minorUnits = 2},
    {.code = "CAD", .minorUnits = 2}, {.code = "CHF", .minorUnits = 2},
    {.code = "CLF", .minorUnits = 4}, {.code = "CLP", .minorUnits = 0},
    {.code = "CNY", .minorUnits = 2}, {.code = "COP", .minorUnits = 2},
    {.code = "CRC", .minorUnits = 2}, {.code = "DOP", .minorUnits = 2},
    {.code = "EUR", .minorUnits = 2}, {.code = "GBP", .minorUnits = 2},
    {.code = "GTQ", .minorUnits = 2}, {.code = "HNL", .minorUnits = 2},
    {.code = "HUF", .minorUnits = 2}, {.code = "INR", .minorUnits = 2},
    {.code = "ISK", .minorUnits = 0}, {.code = "JOD", .minorUnits = 3},
    {.code = "JPY", .minorUnits = 0}, {.code = "KRW", .minorUnits = 0},
    {.code = "KWD", .minorUnits = 3}, {.code = "MXN", .minorUnits = 2},
    {.code = "NIO", .minorUnits = 2}, {.code = "OMR", .minorUnits = 3},
    {.code = "PAB", .minorUnits = 2}, {.code = "PEN", .minorUnits = 2},
    {.code = "PYG", .minorUnits = 0}, {.code = "TND", .minorUnits = 3},
    {.code = "USD", .minorUnits = 2}, {.code = "UYU", .minorUnits = 2},
    {.code = "VES", .minorUnits = 2},
}};

constexpr auto CATALOG = std::array<nacar::Currency, 33>{
    nacar::currencies::ARS, nacar::currencies::BHD, nacar::currencies::BOB,
    nacar::currencies::BRL, nacar::currencies::CAD, nacar::currencies::CHF,
    nacar::currencies::CLF, nacar::currencies::CLP, nacar::currencies::CNY,
    nacar::currencies::COP, nacar::currencies::CRC, nacar::currencies::DOP,
    nacar::currencies::EUR, nacar::currencies::GBP, nacar::currencies::GTQ,
    nacar::currencies::HNL, nacar::currencies::HUF, nacar::currencies::INR,
    nacar::currencies::ISK, nacar::currencies::JOD, nacar::currencies::JPY,
    nacar::currencies::KRW, nacar::currencies::KWD, nacar::currencies::MXN,
    nacar::currencies::NIO, nacar::currencies::OMR, nacar::currencies::PAB,
    nacar::currencies::PEN, nacar::currencies::PYG, nacar::currencies::TND,
    nacar::currencies::USD, nacar::currencies::UYU, nacar::currencies::VES,
};
}

TEST_CASE(
    "Money currency lookup returns the ISO 4217 minor units of every code")
{
  for (const auto& expected : ISO_4217_MINOR_UNITS) {
    const auto currency = nacar::findCurrency(expected.code);

    REQUIRE(currency.has_value());
    CHECK(currency->code == expected.code);
    CHECK(currency->minorUnits == expected.minorUnits);
  }
}

TEST_CASE("Money currency constants match what findCurrency returns")
{
  for (const auto& constant : CATALOG) {
    const auto found = nacar::findCurrency(constant.code);

    REQUIRE(found.has_value());
    CHECK(*found == constant);
  }
}

TEST_CASE("Money currency constants carry the ISO 4217 minor units")
{
  CHECK(nacar::currencies::CLP.minorUnits == 0);
  CHECK(nacar::currencies::ISK.minorUnits == 0);
  CHECK(nacar::currencies::JPY.minorUnits == 0);
  CHECK(nacar::currencies::KRW.minorUnits == 0);
  CHECK(nacar::currencies::PYG.minorUnits == 0);
  CHECK(nacar::currencies::BHD.minorUnits == 3);
  CHECK(nacar::currencies::JOD.minorUnits == 3);
  CHECK(nacar::currencies::KWD.minorUnits == 3);
  CHECK(nacar::currencies::OMR.minorUnits == 3);
  CHECK(nacar::currencies::TND.minorUnits == 3);
  CHECK(nacar::currencies::CLF.minorUnits == 4);
  CHECK(nacar::currencies::USD.minorUnits == 2);
  CHECK(nacar::currencies::EUR.minorUnits == 2);
  CHECK(nacar::currencies::GBP.minorUnits == 2);
  CHECK(nacar::currencies::MXN.minorUnits == 2);
  CHECK(nacar::currencies::BRL.minorUnits == 2);
  CHECK(nacar::currencies::ARS.minorUnits == 2);
  CHECK(nacar::currencies::PEN.minorUnits == 2);
  CHECK(nacar::currencies::COP.minorUnits == 2);
}

TEST_CASE("Money currency catalog has 33 distinct codes")
{
  CHECK(CATALOG.size() == ISO_4217_MINOR_UNITS.size());
  for (const auto& constant : CATALOG) {
    CHECK(std::ranges::count(CATALOG, constant.code, &nacar::Currency::code) ==
          1);
  }
}

TEST_CASE("Money findCurrency rejects a code that is not an exact uppercase "
          "catalog code")
{
  const auto code =
      GENERATE(as<std::string_view>{}, "usd", "Usd", "US", "USDX", "", " USD",
               "USD ", "US D", "XXX", "EURO", "0", "ZZZ");

  const auto currency = nacar::findCurrency(code);

  REQUIRE(!currency.has_value());
  CHECK(nacar::is(currency.error(), nacar::money_errors::UNKNOWN_CURRENCY));
}

TEST_CASE("Money findCurrency rejects a code with an embedded NUL byte")
{
  const auto code = std::string_view{"USD\0", 4};

  const auto currency = nacar::findCurrency(code);

  REQUIRE(!currency.has_value());
  CHECK(nacar::is(currency.error(), nacar::money_errors::UNKNOWN_CURRENCY));
}

TEST_CASE("Money findCurrency reports the unknown currency with its message")
{
  const auto currency = nacar::findCurrency("usd");

  REQUIRE(!currency.has_value());
  CHECK(currency.error().definition->code == "money.unknown-currency");
  CHECK(currency.error().detail.empty());
}

TEST_CASE("Money currency equality compares the minor units too")
{
  const auto usd = nacar::Currency{.code = "USD", .minorUnits = 2};

  CHECK(usd == nacar::currencies::USD);
  CHECK(usd != nacar::Currency{.code = "USD", .minorUnits = 3});
  CHECK(usd != nacar::currencies::EUR);
}

TEST_CASE("Money error catalog carries the module codes and English messages")
{
  CHECK(nacar::money_errors::CURRENCY_MISMATCH.code ==
        "money.currency-mismatch");
  CHECK(nacar::money_errors::ARITHMETIC_OVERFLOW.code == "money.overflow");
  CHECK(nacar::money_errors::INVALID_AMOUNT.code == "money.invalid-amount");
  CHECK(nacar::money_errors::UNKNOWN_CURRENCY.code == "money.unknown-currency");
  CHECK(nacar::money_errors::INVALID_CURRENCY.code == "money.invalid-currency");
  CHECK(nacar::money_errors::INVALID_CURRENCY.message ==
        "Invalid currency, minor units must be between 0 and 18");
  CHECK(nacar::money_errors::INVALID_RATIO.code == "money.invalid-ratio");
  CHECK(nacar::money_errors::INVALID_WEIGHTS.code == "money.invalid-weights");
  CHECK_FALSE(nacar::money_errors::ARITHMETIC_OVERFLOW.message.empty());
}
