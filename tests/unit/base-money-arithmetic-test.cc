#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/test/seeded-random.hxx>

namespace
{
constexpr auto MAX_INT64 = std::numeric_limits<std::int64_t>::max();
constexpr auto MIN_INT64 = std::numeric_limits<std::int64_t>::min();
constexpr auto TWO_TO_62 = std::int64_t{4611686018427387904};

nacar::Money usd(std::int64_t minor)
{
  return nacar::Money{.minor = minor, .currency = nacar::currencies::USD};
}

nacar::Ratio ratioOf(std::int64_t numerator, std::int64_t denominator)
{
  return nacar::Ratio{.numerator = numerator, .denominator = denominator};
}

void expectMinor(const nacar::Result<nacar::Money>& result,
                 std::int64_t expected)
{
  REQUIRE(result.has_value());
  CHECK(result->minor == expected);
}

void expectError(const nacar::Result<nacar::Money>& result,
                 const nacar::ErrorDefinition& definition)
{
  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), definition));
}

void expectSum(std::int64_t left, std::int64_t right, std::int64_t expected)
{
  expectMinor(nacar::add(usd(left), usd(right)), expected);
}

void expectSumOverflows(std::int64_t left, std::int64_t right)
{
  expectError(nacar::add(usd(left), usd(right)),
              nacar::money_errors::ARITHMETIC_OVERFLOW);
}

void expectDifference(std::int64_t left, std::int64_t right,
                      std::int64_t expected)
{
  expectMinor(nacar::subtract(usd(left), usd(right)), expected);
}

void expectDifferenceOverflows(std::int64_t left, std::int64_t right)
{
  expectError(nacar::subtract(usd(left), usd(right)),
              nacar::money_errors::ARITHMETIC_OVERFLOW);
}

void expectProduct(std::int64_t minor, nacar::Ratio ratio,
                   std::int64_t expected)
{
  expectMinor(nacar::multiply(usd(minor), ratio), expected);
}

void expectProductOverflows(std::int64_t minor, nacar::Ratio ratio)
{
  expectError(nacar::multiply(usd(minor), ratio),
              nacar::money_errors::ARITHMETIC_OVERFLOW);
}
}

TEST_CASE("Money add returns the sum in the currency of its operands")
{
  const auto sum = nacar::add(usd(1250), usd(-50));

  REQUIRE(sum.has_value());
  CHECK(*sum == usd(1200));
  CHECK(sum->currency == nacar::currencies::USD);
}

TEST_CASE("Money add accepts sums that land on the int64 limits")
{
  expectSum(MAX_INT64, 0, MAX_INT64);
  expectSum(MIN_INT64, 0, MIN_INT64);
  expectSum(MAX_INT64, MIN_INT64, -1);
  expectSum(MIN_INT64, MAX_INT64, -1);
  expectSum(MAX_INT64, -1, MAX_INT64 - 1);
  expectSum(MIN_INT64, 1, MIN_INT64 + 1);
  expectSum(TWO_TO_62, TWO_TO_62 - 1, MAX_INT64);
  expectSum(-TWO_TO_62, -TWO_TO_62, MIN_INT64);
  expectSum(MAX_INT64 - 1, 1, MAX_INT64);
  expectSum(MIN_INT64 + 1, -1, MIN_INT64);
}

TEST_CASE("Money add reports overflow one unit past the int64 limits")
{
  expectSumOverflows(MAX_INT64, 1);
  expectSumOverflows(1, MAX_INT64);
  expectSumOverflows(MIN_INT64, -1);
  expectSumOverflows(-1, MIN_INT64);
  expectSumOverflows(TWO_TO_62, TWO_TO_62);
  expectSumOverflows(MAX_INT64 - 1, 2);
  expectSumOverflows(MIN_INT64 + 1, -2);
}

TEST_CASE("Money add reports overflow when both operands are at the same limit")
{
  expectSumOverflows(MAX_INT64, MAX_INT64);
  expectSumOverflows(MIN_INT64, MIN_INT64);
}

TEST_CASE("Money add rejects operands in different currencies")
{
  const auto euros =
      nacar::Money{.minor = 100, .currency = nacar::currencies::EUR};

  expectError(nacar::add(usd(100), euros),
              nacar::money_errors::CURRENCY_MISMATCH);
  expectError(nacar::add(euros, usd(100)),
              nacar::money_errors::CURRENCY_MISMATCH);
}

TEST_CASE("Money add reports a currency mismatch before an overflow")
{
  const auto euros =
      nacar::Money{.minor = MAX_INT64, .currency = nacar::currencies::EUR};

  expectError(nacar::add(usd(MAX_INT64), euros),
              nacar::money_errors::CURRENCY_MISMATCH);
}

TEST_CASE(
    "Money add rejects a currency with the same code but other minor units")
{
  const auto other =
      nacar::Money{.minor = 1,
                   .currency = nacar::Currency{.code = "USD", .minorUnits = 3}};

  expectError(nacar::add(usd(1), other),
              nacar::money_errors::CURRENCY_MISMATCH);
}

TEST_CASE(
    "Money subtract returns the difference in the currency of its operands")
{
  const auto difference = nacar::subtract(usd(1250), usd(50));

  REQUIRE(difference.has_value());
  CHECK(*difference == usd(1200));
  CHECK(difference->currency == nacar::currencies::USD);
}

TEST_CASE("Money subtract accepts differences that land on the int64 limits")
{
  expectDifference(-1, MAX_INT64, MIN_INT64);
  expectDifference(MIN_INT64, -1, MIN_INT64 + 1);
  expectDifference(MAX_INT64, 1, MAX_INT64 - 1);
  expectDifference(MAX_INT64, 0, MAX_INT64);
  expectDifference(MIN_INT64, 0, MIN_INT64);
  expectDifference(0, -MAX_INT64, MAX_INT64);
  expectDifference(MIN_INT64, MIN_INT64, 0);
  expectDifference(MAX_INT64, MAX_INT64, 0);
  expectDifference(-TWO_TO_62, TWO_TO_62, MIN_INT64);
  expectDifference(MAX_INT64 - 1, -1, MAX_INT64);
  expectDifference(MIN_INT64 + 1, 1, MIN_INT64);
}

TEST_CASE("Money subtract reports overflow one unit past the int64 limits")
{
  expectDifferenceOverflows(MIN_INT64, 1);
  expectDifferenceOverflows(MAX_INT64, -1);
  expectDifferenceOverflows(0, MIN_INT64);
  expectDifferenceOverflows(-2, MAX_INT64);
  expectDifferenceOverflows(MAX_INT64, -2);
  expectDifferenceOverflows(MIN_INT64 + 1, 2);
  expectDifferenceOverflows(MIN_INT64, MAX_INT64);
  expectDifferenceOverflows(MAX_INT64, MIN_INT64);
}

TEST_CASE("Money subtract rejects operands in different currencies")
{
  const auto pesos =
      nacar::Money{.minor = 100, .currency = nacar::currencies::MXN};

  expectError(nacar::subtract(usd(100), pesos),
              nacar::money_errors::CURRENCY_MISMATCH);
  expectError(nacar::subtract(pesos, usd(100)),
              nacar::money_errors::CURRENCY_MISMATCH);
}

TEST_CASE(
    "Money negate flips the sign of every amount except the int64 minimum")
{
  const auto flipped = nacar::negate(usd(1250));

  REQUIRE(flipped.has_value());
  CHECK(*flipped == usd(-1250));
  CHECK(nacar::negate(usd(-1250))->minor == 1250);
  CHECK(nacar::negate(usd(0))->minor == 0);
  CHECK(nacar::negate(usd(MAX_INT64))->minor == -MAX_INT64);
  CHECK(nacar::negate(usd(MIN_INT64 + 1))->minor == MAX_INT64);
}

TEST_CASE("Money negate reports overflow for the int64 minimum")
{
  expectError(nacar::negate(usd(MIN_INT64)),
              nacar::money_errors::ARITHMETIC_OVERFLOW);
}

TEST_CASE("Money negate keeps the currency")
{
  const auto flipped = nacar::negate(usd(7));

  REQUIRE(flipped.has_value());
  CHECK(flipped->currency == nacar::currencies::USD);
}

TEST_CASE("Money multiply rounds a half to the even neighbour")
{
  expectProduct(25, ratioOf(1, 10), 2);
  expectProduct(35, ratioOf(1, 10), 4);
  expectProduct(-25, ratioOf(1, 10), -2);
  expectProduct(-35, ratioOf(1, 10), -4);
  expectProduct(15, ratioOf(1, 10), 2);
  expectProduct(5, ratioOf(1, 2), 2);
  expectProduct(7, ratioOf(1, 2), 4);
  expectProduct(1, ratioOf(1, 2), 0);
  expectProduct(3, ratioOf(1, 2), 2);
}

TEST_CASE("Money multiply rounds a fraction below or above one half")
{
  expectProduct(1, ratioOf(1, 3), 0);
  expectProduct(2, ratioOf(1, 3), 1);
  expectProduct(-1, ratioOf(1, 3), 0);
  expectProduct(-2, ratioOf(1, 3), -1);
  expectProduct(7, ratioOf(1, 3), 2);
  expectProduct(8, ratioOf(1, 3), 3);
}

TEST_CASE("Money multiply returns exact products and keeps the currency")
{
  const auto product = nacar::multiply(usd(1250), ratioOf(3, 2));

  REQUIRE(product.has_value());
  CHECK(*product == usd(1875));
  CHECK(product->currency == nacar::currencies::USD);
  expectProduct(1250, ratioOf(0, 5), 0);
  expectProduct(MAX_INT64, ratioOf(0, 1), 0);
  expectProduct(MIN_INT64, ratioOf(0, 7), 0);
}

TEST_CASE("Money multiply accepts the int64 limits with unit ratios")
{
  expectProduct(MAX_INT64, ratioOf(1, 1), MAX_INT64);
  expectProduct(MIN_INT64, ratioOf(1, 1), MIN_INT64);
  expectProduct(MIN_INT64, ratioOf(1, 2), -TWO_TO_62);
  expectProduct(MIN_INT64, ratioOf(-1, 2), TWO_TO_62);
}

TEST_CASE("Money multiply keeps an intermediate wider than 64 bits exact")
{
  expectProduct(MAX_INT64, ratioOf(3, 3), MAX_INT64);
  expectProduct(MAX_INT64, ratioOf(MAX_INT64, MAX_INT64), MAX_INT64);
  expectProduct(MIN_INT64, ratioOf(MAX_INT64, MAX_INT64), MIN_INT64);
}

TEST_CASE("Money multiply rounds a result at the int64 limit by half even")
{
  expectProduct(MAX_INT64, ratioOf(1, 2), TWO_TO_62);
  expectProduct(-MAX_INT64, ratioOf(1, 2), -TWO_TO_62);
  expectProduct(-1, ratioOf(MAX_INT64, 2), -TWO_TO_62);
}

TEST_CASE(
    "Money multiply reports overflow when the exact product exceeds int64")
{
  expectProductOverflows(MAX_INT64, ratioOf(2, 1));
  expectProductOverflows(MAX_INT64, ratioOf(MAX_INT64, 1));
  expectProductOverflows(MIN_INT64, ratioOf(-1, 1));
  expectProductOverflows(MAX_INT64, ratioOf(MIN_INT64, 1));
  expectProductOverflows(MIN_INT64, ratioOf(MIN_INT64, 1));
  expectProductOverflows(MIN_INT64, ratioOf(MIN_INT64, MAX_INT64));
  expectProductOverflows(3, ratioOf(6148914691236517205LL, 1));
}

TEST_CASE("Money multiply reports overflow when rounding pushes the result "
          "past int64")
{
  expectProductOverflows(3, ratioOf(6148914691236517205LL, 2));
}

TEST_CASE("Money multiply rounds a negative result past the int64 minimum to "
          "the minimum")
{
  expectProduct(-3, ratioOf(6148914691236517205LL, 2), MIN_INT64);
}

TEST_CASE("Money multiply rejects a zero, negative or minimum denominator")
{
  for (const auto denominator :
       {std::int64_t{0}, std::int64_t{-1}, MIN_INT64}) {
    expectError(nacar::multiply(usd(MAX_INT64),
                                ratioOf(MAX_INT64, denominator)),
                nacar::money_errors::INVALID_RATIO);
    expectError(nacar::multiply(usd(0), ratioOf(0, denominator)),
                nacar::money_errors::INVALID_RATIO);
  }
}

TEST_CASE("Money multiply checks the denominator before the overflow")
{
  expectError(nacar::multiply(usd(MAX_INT64), ratioOf(MAX_INT64, 0)),
              nacar::money_errors::INVALID_RATIO);
}

TEST_CASE("Money multiply handles a sign change in the ratio numerator")
{
  expectProduct(MAX_INT64, ratioOf(-1, 1), -MAX_INT64);
  expectProduct(-MAX_INT64, ratioOf(-1, 1), MAX_INT64);
  expectProduct(-1, ratioOf(-1, 2), 0);
}

TEST_CASE("Money multiply matches an int64 oracle with half even rounding for "
          "seeded random cases")
{
  auto generator = nacar::test::SeededRandom{20261214U};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 20000; ++caseIndex) {
    const auto minor = generator.between(-1000000000LL, 1000000000LL);
    const auto numerator = generator.between(-1000000000LL, 1000000000LL);
    const auto denominator = generator.between(1, 1000000000LL);
    const auto product = minor * numerator;
    auto quotient = product / denominator;
    auto remainder = product % denominator;
    if (remainder < 0) {
      quotient -= 1;
      remainder += denominator;
    }
    const auto twice = remainder * 2;
    if (twice > denominator || (twice == denominator && (quotient % 2) != 0)) {
      quotient += 1;
    }

    const auto result =
        nacar::multiply(usd(minor), ratioOf(numerator, denominator));
    if (!result.has_value() || result->minor != quotient) {
      ++failures;
    }
  }

  CHECK(failures == 0);
}

TEST_CASE(
    "Money add and subtract match an int64 oracle for seeded random cases")
{
  auto generator = nacar::test::SeededRandom{20261215U};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 20000; ++caseIndex) {
    const auto left = generator.between(MIN_INT64, MAX_INT64);
    const auto right = generator.between(MIN_INT64, MAX_INT64);
    const auto fitsSum =
        right >= 0 ? left <= MAX_INT64 - right : left >= MIN_INT64 - right;
    const auto fitsDifference =
        right >= 0 ? left >= MIN_INT64 + right : left <= MAX_INT64 + right;

    const auto sum = nacar::add(usd(left), usd(right));
    const auto difference = nacar::subtract(usd(left), usd(right));

    if (fitsSum != sum.has_value() || (fitsSum && sum->minor != left + right)) {
      ++failures;
    }
    if (fitsDifference != difference.has_value() ||
        (fitsDifference && difference->minor != left - right)) {
      ++failures;
    }
  }

  CHECK(failures == 0);
}
