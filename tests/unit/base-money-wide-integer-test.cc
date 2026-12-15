#include "base/money/wide-integer.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/test/seeded-random.hxx>

namespace
{
constexpr auto MAX_UINT64 = std::numeric_limits<std::uint64_t>::max();
constexpr auto TOP_BIT = std::uint64_t{1} << 63U;

nacar::wide::Unsigned128 wideOf(std::uint64_t high, std::uint64_t low)
{
  return nacar::wide::Unsigned128{.high = high, .low = low};
}

nacar::wide::Unsigned128 plusSmall(nacar::wide::Unsigned128 value,
                                   std::uint64_t addend)
{
  const auto low = value.low + addend;
  const auto carry = low < value.low ? std::uint64_t{1} : std::uint64_t{0};
  return wideOf(value.high + carry, low);
}

nacar::wide::Unsigned128 timesSmall(nacar::wide::Unsigned128 value,
                                    std::uint64_t factor)
{
  auto product = nacar::wide::multiply(value.low, factor);
  product.high += value.high * factor;
  return product;
}
}

TEST_CASE("Money wide multiply returns the full 128-bit product")
{
  CHECK(nacar::wide::multiply(0, MAX_UINT64) == wideOf(0, 0));
  CHECK(nacar::wide::multiply(MAX_UINT64, 0) == wideOf(0, 0));
  CHECK(nacar::wide::multiply(1, MAX_UINT64) == wideOf(0, MAX_UINT64));
  CHECK(nacar::wide::multiply(MAX_UINT64, 1) == wideOf(0, MAX_UINT64));
  CHECK(nacar::wide::multiply(std::uint64_t{1} << 32U,
                              std::uint64_t{1} << 32U) == wideOf(1, 0));
  CHECK(nacar::wide::multiply(TOP_BIT, 2) == wideOf(1, 0));
  CHECK(nacar::wide::multiply(MAX_UINT64, MAX_UINT64) ==
        wideOf(MAX_UINT64 - 1, 1));
  CHECK(nacar::wide::multiply(0xFFFFFFFFU, 0xFFFFFFFFU) ==
        wideOf(0, 0xFFFFFFFE00000001ULL));
  CHECK(nacar::wide::multiply(0x100000000ULL, 0xFFFFFFFFULL) ==
        wideOf(0, 0xFFFFFFFF00000000ULL));
}

TEST_CASE(
    "Money wide divide returns the quotient and remainder of small operands")
{
  const auto division = nacar::wide::divide(wideOf(0, 10), 3);

  CHECK(division.quotient == wideOf(0, 3));
  CHECK(division.remainder == 1);
}

TEST_CASE("Money wide divide keeps a quotient wider than 64 bits")
{
  const auto division =
      nacar::wide::divide(wideOf(MAX_UINT64, MAX_UINT64), MAX_UINT64);

  CHECK(division.quotient == wideOf(1, 1));
  CHECK(division.remainder == 0);
}

TEST_CASE("Money wide divide handles a divisor above the top bit")
{
  const auto division = nacar::wide::divide(wideOf(1, 0), TOP_BIT + 1);

  CHECK(division.quotient == wideOf(0, 1));
  CHECK(division.remainder == TOP_BIT - 1);
}

TEST_CASE("Money wide divide returns the dividend itself for a divisor of one")
{
  const auto division = nacar::wide::divide(wideOf(123, 456), 1);

  CHECK(division.quotient == wideOf(123, 456));
  CHECK(division.remainder == 0);
}

TEST_CASE("Money wide divide handles the top bit of the dividend")
{
  const auto division = nacar::wide::divide(wideOf(TOP_BIT, 0), TOP_BIT);

  CHECK(division.quotient == wideOf(1, 0));
  CHECK(division.remainder == 0);
  CHECK(nacar::wide::divide(wideOf(TOP_BIT, 0), 2).quotient ==
        wideOf(TOP_BIT >> 1U, 0));
}

TEST_CASE("Money wide divide reproduces a seeded random product exactly")
{
  auto generator = nacar::test::SeededRandom{20261214U};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 20000; ++caseIndex) {
    const auto left = generator.next();
    const auto right = generator.next();
    const auto shift = generator.next() % 64U;
    const auto divisor = (generator.next() >> shift) | 1U;
    const auto product = nacar::wide::multiply(left, right);

    const auto division = nacar::wide::divide(product, divisor);
    const auto rebuilt =
        plusSmall(timesSmall(division.quotient, divisor), division.remainder);
    if (rebuilt != product || division.remainder >= divisor) {
      ++failures;
    }
  }

  CHECK(failures == 0);
}
