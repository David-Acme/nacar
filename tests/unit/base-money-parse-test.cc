#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/test/seeded-random.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace
{
constexpr auto MAX_INT64 = std::numeric_limits<std::int64_t>::max();
constexpr auto MIN_INT64 = std::numeric_limits<std::int64_t>::min();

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

nacar::Money usd(std::int64_t minor)
{
  return nacar::Money{.minor = minor, .currency = nacar::currencies::USD};
}

nacar::Currency withMinorUnits(std::int32_t minorUnits)
{
  return nacar::Currency{.code = "XXX", .minorUnits = minorUnits};
}

std::string formatted(nacar::Money value)
{
  const auto text = nacar::formatMoneyPlain(value);
  REQUIRE(text.has_value());
  return *text;
}

struct ParsedSpec
{
  std::string_view text;
  nacar::Currency currency;
  std::int64_t expected;
};

void expectParsed(ParsedSpec spec)
{
  const auto money = nacar::parseMoney(spec.text, spec.currency);

  REQUIRE(money.has_value());
  CHECK(money->minor == spec.expected);
  CHECK(money->currency == spec.currency);
}

struct ParseErrorSpec
{
  std::string_view text;
  nacar::Currency currency;
  const nacar::ErrorDefinition& definition;
};

void expectParseError(ParseErrorSpec spec)
{
  const auto money = nacar::parseMoney(spec.text, spec.currency);

  REQUIRE(!money.has_value());
  CHECK(nacar::is(money.error(), spec.definition));
}
}

TEST_CASE("Money parse reads two-decimal amounts in USD")
{
  expectParsed(ParsedSpec{.text = "0",
                          .currency = nacar::currencies::USD,
                          .expected = 0});
  expectParsed(ParsedSpec{.text = "0.00",
                          .currency = nacar::currencies::USD,
                          .expected = 0});
  expectParsed(ParsedSpec{.text = "12.34",
                          .currency = nacar::currencies::USD,
                          .expected = 1234});
  expectParsed(ParsedSpec{.text = "-12.34",
                          .currency = nacar::currencies::USD,
                          .expected = -1234});
  expectParsed(ParsedSpec{.text = "0.01",
                          .currency = nacar::currencies::USD,
                          .expected = 1});
  expectParsed(ParsedSpec{.text = "-0.01",
                          .currency = nacar::currencies::USD,
                          .expected = -1});
  expectParsed(ParsedSpec{.text = "1500",
                          .currency = nacar::currencies::USD,
                          .expected = 150000});
}

TEST_CASE("Money parse pads a short fraction with zeros")
{
  expectParsed(ParsedSpec{.text = "0.5",
                          .currency = nacar::currencies::USD,
                          .expected = 50});
  expectParsed(ParsedSpec{.text = "1.5",
                          .currency = nacar::currencies::USD,
                          .expected = 150});
}

TEST_CASE("Money parse accepts a negative zero as zero")
{
  expectParsed(ParsedSpec{.text = "-0",
                          .currency = nacar::currencies::USD,
                          .expected = 0});
  expectParsed(ParsedSpec{.text = "-0.00",
                          .currency = nacar::currencies::USD,
                          .expected = 0});
  expectParsed(ParsedSpec{.text = "-0",
                          .currency = nacar::currencies::CLF,
                          .expected = 0});
}

TEST_CASE("Money parse accepts leading zeros")
{
  expectParsed(ParsedSpec{.text = "000000000000000000000000000001.10",
                          .currency = nacar::currencies::USD,
                          .expected = 110});
  expectParsed(ParsedSpec{.text = "-000.05",
                          .currency = nacar::currencies::USD,
                          .expected = -5});
}

TEST_CASE("Money parse reads whole pesos in CLP with no fraction")
{
  expectParsed(ParsedSpec{.text = "1500",
                          .currency = nacar::currencies::CLP,
                          .expected = 1500});
  expectParsed(ParsedSpec{.text = "0",
                          .currency = nacar::currencies::CLP,
                          .expected = 0});
  expectParsed(ParsedSpec{.text = "-1",
                          .currency = nacar::currencies::CLP,
                          .expected = -1});
}

TEST_CASE("Money parse reads four decimals in CLF")
{
  expectParsed(ParsedSpec{.text = "0.0005",
                          .currency = nacar::currencies::CLF,
                          .expected = 5});
  expectParsed(ParsedSpec{.text = "-0.0001",
                          .currency = nacar::currencies::CLF,
                          .expected = -1});
  expectParsed(ParsedSpec{.text = "1",
                          .currency = nacar::currencies::CLF,
                          .expected = 10000});
  expectParsed(ParsedSpec{.text = "0.0000",
                          .currency = nacar::currencies::CLF,
                          .expected = 0});
}

TEST_CASE("Money parse reads three decimals in BHD")
{
  expectParsed(ParsedSpec{.text = "1.234",
                          .currency = nacar::currencies::BHD,
                          .expected = 1234});
  expectParsed(ParsedSpec{.text = "1.2",
                          .currency = nacar::currencies::BHD,
                          .expected = 1200});
}

TEST_CASE("Money parse accepts the int64 limits in USD")
{
  expectParsed(ParsedSpec{.text = "92233720368547758.07",
                          .currency = nacar::currencies::USD,
                          .expected = MAX_INT64});
  expectParsed(ParsedSpec{.text = "-92233720368547758.08",
                          .currency = nacar::currencies::USD,
                          .expected = MIN_INT64});
}

TEST_CASE("Money parse accepts the int64 limits with no fraction digits")
{
  expectParsed(ParsedSpec{.text = "9223372036854775807",
                          .currency = withMinorUnits(0),
                          .expected = MAX_INT64});
  expectParsed(ParsedSpec{.text = "-9223372036854775808",
                          .currency = withMinorUnits(0),
                          .expected = MIN_INT64});
}

TEST_CASE("Money parse accepts the int64 limits at eighteen minor digits")
{
  const auto eighteen = withMinorUnits(18);

  expectParsed(ParsedSpec{.text = "9.223372036854775807",
                          .currency = eighteen,
                          .expected = MAX_INT64});
  expectParsed(ParsedSpec{.text = "-9.223372036854775808",
                          .currency = eighteen,
                          .expected = MIN_INT64});
  expectParsed(ParsedSpec{.text = "0.000000000000000001",
                          .currency = eighteen,
                          .expected = 1});
}

TEST_CASE("Money parse rejects malformed text with INVALID_AMOUNT")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "", "-", ".5", "-.5", "5.", "1.2.3",
               "+1", " 1", "1 ", "1 000", "1,000.00", "1e3", "0x1F", "12.3a",
               "1_000", "--1", "1-", "1.-5",
               "\xE2\x88\x92"
               "1",
               "\xD9\xA1", "\xD9\xA1.5", "1\n", "\t1", ".", "-.", "--", "1..0",
               "1.5-");

  expectParseError(
      ParseErrorSpec{.text = text,
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
}

TEST_CASE("Money parse rejects a fraction longer than the minor units")
{
  expectParseError(
      ParseErrorSpec{.text = "1.234",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
  expectParseError(
      ParseErrorSpec{.text = "0.001",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
  expectParseError(
      ParseErrorSpec{.text = "1500.0",
                     .currency = nacar::currencies::CLP,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
  expectParseError(
      ParseErrorSpec{.text = "1.5",
                     .currency = nacar::currencies::CLP,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
  expectParseError(
      ParseErrorSpec{.text = "0.00001",
                     .currency = nacar::currencies::CLF,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
}

TEST_CASE("Money parse reports malformed text before an overflow")
{
  const auto digits = std::string(400, '9');

  expectParseError(
      ParseErrorSpec{.text = digits + "x",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
  expectParseError(
      ParseErrorSpec{.text = digits + ".001",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
}

TEST_CASE("Money parse reports an amount one unit past the int64 limits as "
          "ARITHMETIC_OVERFLOW")
{
  expectParseError(
      ParseErrorSpec{.text = "92233720368547758.08",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "92233720368547758.10",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "-92233720368547758.09",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "92233720368547759",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "-9223372036854775809",
                     .currency = withMinorUnits(0),
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "9.223372036854775808",
                     .currency = withMinorUnits(18),
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "-9.223372036854775809",
                     .currency = withMinorUnits(18),
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
}

TEST_CASE("Money parse reports a very long amount as ARITHMETIC_OVERFLOW")
{
  expectParseError(
      ParseErrorSpec{.text = "9999999999999999999999",
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = std::string(400, '9'),
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
  expectParseError(
      ParseErrorSpec{.text = "-" + std::string(400, '9'),
                     .currency = nacar::currencies::USD,
                     .definition = nacar::money_errors::ARITHMETIC_OVERFLOW});
}

TEST_CASE("Money parse and format reject minor units outside zero to eighteen")
{
  const auto currency =
      GENERATE(as<nacar::Currency>{}, withMinorUnits(-1), withMinorUnits(19),
               withMinorUnits(std::numeric_limits<std::int32_t>::max()),
               withMinorUnits(std::numeric_limits<std::int32_t>::min()));

  expectParseError(
      ParseErrorSpec{.text = "1",
                     .currency = currency,
                     .definition = nacar::money_errors::INVALID_CURRENCY});
  const auto text =
      nacar::formatMoneyPlain(nacar::Money{.minor = 1, .currency = currency});
  REQUIRE(!text.has_value());
  CHECK(nacar::is(text.error(), nacar::money_errors::INVALID_CURRENCY));
}

TEST_CASE("Money parse reports an invalid currency before a malformed amount")
{
  expectParseError(
      ParseErrorSpec{.text = "not money",
                     .currency = withMinorUnits(19),
                     .definition = nacar::money_errors::INVALID_CURRENCY});
  expectParseError(
      ParseErrorSpec{.text = "",
                     .currency = withMinorUnits(19),
                     .definition = nacar::money_errors::INVALID_CURRENCY});
}

TEST_CASE("Money accepts eighteen minor units in both directions")
{
  const auto eighteen = withMinorUnits(18);

  expectParsed(ParsedSpec{.text = "0.000000000000000001",
                          .currency = eighteen,
                          .expected = 1});
  expectParsed(ParsedSpec{.text = "9.223372036854775807",
                          .currency = eighteen,
                          .expected = MAX_INT64});
  CHECK(formatted(nacar::Money{.minor = 1, .currency = eighteen}) ==
        "0.000000000000000001");
  CHECK(formatted(nacar::Money{.minor = MAX_INT64, .currency = eighteen}) ==
        "9.223372036854775807");
}

TEST_CASE("Money format returns its text as a Result")
{
  const auto text = nacar::formatMoneyPlain(usd(-1234));

  REQUIRE(text.has_value());
  CHECK(*text == "-12.34");
}

TEST_CASE("Money format writes the minor units of every amount")
{
  CHECK(formatted(usd(-1234)) == "-12.34");
  CHECK(formatted(usd(5)) == "0.05");
  CHECK(formatted(usd(-5)) == "-0.05");
  CHECK(formatted(usd(1)) == "0.01");
  CHECK(formatted(usd(100)) == "1.00");
  CHECK(formatted(usd(0)) == "0.00");
}

TEST_CASE("Money format writes no decimal point for zero minor units")
{
  CHECK(formatted(nacar::Money{.minor = 1500,
                               .currency = nacar::currencies::CLP}) == "1500");
  CHECK(formatted(nacar::Money{.minor = 0,
                               .currency = nacar::currencies::CLP}) == "0");
  CHECK(formatted(nacar::Money{.minor = -1,
                               .currency = nacar::currencies::CLP}) == "-1");
}

TEST_CASE("Money format writes four decimals for CLF")
{
  CHECK(formatted(
            nacar::Money{.minor = -1, .currency = nacar::currencies::CLF}) ==
        "-0.0001");
  CHECK(
      formatted(nacar::Money{.minor = 5, .currency = nacar::currencies::CLF}) ==
      "0.0005");
  CHECK(
      formatted(nacar::Money{.minor = 0, .currency = nacar::currencies::CLF}) ==
      "0.0000");
}

TEST_CASE("Money format writes the int64 limits without overflow")
{
  CHECK(formatted(usd(MIN_INT64)) == "-92233720368547758.08");
  CHECK(formatted(usd(MAX_INT64)) == "92233720368547758.07");
  CHECK(formatted(
            nacar::Money{.minor = MIN_INT64, .currency = withMinorUnits(0)}) ==
        "-9223372036854775808");
  CHECK(formatted(
            nacar::Money{.minor = MIN_INT64, .currency = withMinorUnits(18)}) ==
        "-9.223372036854775808");
  CHECK(formatted(
            nacar::Money{.minor = MAX_INT64, .currency = withMinorUnits(18)}) ==
        "9.223372036854775807");
}

TEST_CASE("Money format pads a tiny amount to the minor units")
{
  CHECK(formatted(nacar::Money{.minor = 1, .currency = withMinorUnits(18)}) ==
        "0.000000000000000001");
  CHECK(formatted(nacar::Money{.minor = 0, .currency = withMinorUnits(18)}) ==
        "0.000000000000000000");
}

TEST_CASE("Money parse and format round trip every catalog currency for the "
          "int64 limits and seeded random amounts")
{
  auto generator = nacar::test::SeededRandom{20261214U};
  auto failures = std::size_t{0};

  for (const auto currency : CATALOG) {
    const auto values =
        std::array<std::int64_t, 8>{MIN_INT64, MAX_INT64, 0,   1,
                                    -1,        10,        -10, 100};
    for (const auto value : values) {
      const auto text =
          formatted(nacar::Money{.minor = value, .currency = currency});
      const auto parsed = nacar::parseMoney(text, currency);
      if (!parsed.has_value() || parsed->minor != value) {
        ++failures;
      }
    }
    for (auto caseIndex = 0; caseIndex < 2000; ++caseIndex) {
      const auto value = generator.between(MIN_INT64, MAX_INT64);
      const auto text =
          formatted(nacar::Money{.minor = value, .currency = currency});
      const auto parsed = nacar::parseMoney(text, currency);
      if (!parsed.has_value() || parsed->minor != value) {
        ++failures;
      }
    }
  }

  CHECK(failures == 0);
}

TEST_CASE("Money format always writes exactly the minor units of the currency")
{
  auto generator = nacar::test::SeededRandom{20261215U};
  auto failures = std::size_t{0};

  for (const auto currency : CATALOG) {
    for (auto caseIndex = 0; caseIndex < 200; ++caseIndex) {
      const auto text = formatted(
          nacar::Money{.minor = generator.between(MIN_INT64, MAX_INT64),
                       .currency = currency});
      const auto point = text.find('.');
      const auto fractionDigits =
          point < text.size() ? text.size() - point - 1 : std::size_t{0};
      if (std::cmp_not_equal(fractionDigits, currency.minorUnits)) {
        ++failures;
      }
    }
  }

  CHECK(failures == 0);
}

TEST_CASE(
    "Money parse accepts only canonical round trips for seeded random text")
{
  constexpr auto ALPHABET = std::string_view{"-.0123456789x +"};
  auto generator = nacar::test::SeededRandom{20261216U};
  auto accepted = std::size_t{0};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 50000; ++caseIndex) {
    auto text = std::string{};
    const auto size = static_cast<std::size_t>(generator.between(0, 14));
    for (auto index = std::size_t{0}; index < size; ++index) {
      text.push_back(ALPHABET[generator.below(ALPHABET.size())]);
    }

    const auto parsed = nacar::parseMoney(text, nacar::currencies::USD);
    if (!parsed.has_value()) {
      if (!nacar::is(parsed.error(), nacar::money_errors::INVALID_AMOUNT) &&
          !nacar::is(parsed.error(),
                     nacar::money_errors::ARITHMETIC_OVERFLOW)) {
        ++failures;
      }
      continue;
    }
    ++accepted;
    const auto again =
        nacar::parseMoney(formatted(*parsed), nacar::currencies::USD);
    if (!again.has_value() || again->minor != parsed->minor) {
      ++failures;
    }
  }

  CHECK(failures == 0);
  CHECK(accepted > 0);
}

TEST_CASE("Money parse and format handle a single minor unit")
{
  const auto tenths = withMinorUnits(1);

  expectParsed(ParsedSpec{.text = "0.5", .currency = tenths, .expected = 5});
  expectParsed(
      ParsedSpec{.text = "-12.3", .currency = tenths, .expected = -123});
  expectParseError(
      ParseErrorSpec{.text = "0.55",
                     .currency = tenths,
                     .definition = nacar::money_errors::INVALID_AMOUNT});
  CHECK(formatted(nacar::Money{.minor = 5, .currency = tenths}) == "0.5");
  CHECK(formatted(nacar::Money{.minor = -123, .currency = tenths}) == "-12.3");
  CHECK(formatted(nacar::Money{.minor = 40, .currency = tenths}) == "4.0");
}

TEST_CASE("Money format writes a cent amount that parses back")
{
  const auto text = formatted(usd(12));

  CHECK(text == "0.12");
  CHECK(nacar::parseMoney(text, nacar::currencies::USD).has_value());
}
