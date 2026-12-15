#include <array>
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
#include <span>
#include <vector>

namespace
{
constexpr auto MAX_INT64 = std::numeric_limits<std::int64_t>::max();
constexpr auto MIN_INT64 = std::numeric_limits<std::int64_t>::min();
constexpr auto TWO_TO_62 = std::int64_t{4611686018427387904};

nacar::Money usd(std::int64_t minor)
{
  return nacar::Money{.minor = minor, .currency = nacar::currencies::USD};
}

template <std::size_t Count>
nacar::Result<std::vector<nacar::Money>>
split(std::int64_t total, const std::array<std::int64_t, Count>& weights)
{
  return nacar::allocate(usd(total), weights);
}

std::vector<std::int64_t>
minorsOf(const nacar::Result<std::vector<nacar::Money>>& parts)
{
  REQUIRE(parts.has_value());
  auto minors = std::vector<std::int64_t>{};
  for (const auto& part : *parts) {
    minors.push_back(part.minor);
  }
  return minors;
}

void expectInvalidWeights(const nacar::Result<std::vector<nacar::Money>>& parts)
{
  REQUIRE(!parts.has_value());
  CHECK(nacar::is(parts.error(), nacar::money_errors::INVALID_WEIGHTS));
}
}

TEST_CASE("Money allocate gives the extra units to the lowest indexes on a tie")
{
  CHECK(minorsOf(split(100, std::array<std::int64_t, 3>{1, 1, 1})) ==
        std::vector<std::int64_t>{34, 33, 33});
  CHECK(minorsOf(split(10, std::array<std::int64_t, 4>{1, 1, 1, 1})) ==
        std::vector<std::int64_t>{3, 3, 2, 2});
}

TEST_CASE("Money allocate mirrors a negative total")
{
  CHECK(minorsOf(split(-100, std::array<std::int64_t, 3>{1, 1, 1})) ==
        std::vector<std::int64_t>{-34, -33, -33});
  CHECK(minorsOf(split(-10, std::array<std::int64_t, 2>{1, 2})) ==
        std::vector<std::int64_t>{-3, -7});
  CHECK(minorsOf(split(-1, std::array<std::int64_t, 2>{1, 1})) ==
        std::vector<std::int64_t>{-1, 0});
}

TEST_CASE("Money allocate gives the extra unit to the largest remainder before "
          "the lowest index")
{
  CHECK(minorsOf(split(10, std::array<std::int64_t, 2>{1, 2})) ==
        std::vector<std::int64_t>{3, 7});
}

TEST_CASE("Money allocate gives a zero weight no part of the total")
{
  CHECK(minorsOf(split(5, std::array<std::int64_t, 2>{0, 1})) ==
        std::vector<std::int64_t>{0, 5});
  CHECK(minorsOf(split(7, std::array<std::int64_t, 3>{0, 0, 1})) ==
        std::vector<std::int64_t>{0, 0, 7});
  CHECK(minorsOf(split(3, std::array<std::int64_t, 3>{0, 5, 0})) ==
        std::vector<std::int64_t>{0, 3, 0});
}

TEST_CASE("Money allocate returns zeros for a zero total")
{
  CHECK(minorsOf(split(0, std::array<std::int64_t, 2>{2, 3})) ==
        std::vector<std::int64_t>{0, 0});
  CHECK(minorsOf(split(0, std::array<std::int64_t, 1>{1})) ==
        std::vector<std::int64_t>{0});
}

TEST_CASE("Money allocate returns the whole total for a single weight")
{
  CHECK(minorsOf(split(1250, std::array<std::int64_t, 1>{7})) ==
        std::vector<std::int64_t>{1250});
  CHECK(minorsOf(split(MAX_INT64, std::array<std::int64_t, 1>{1})) ==
        std::vector<std::int64_t>{MAX_INT64});
  CHECK(minorsOf(split(MIN_INT64, std::array<std::int64_t, 1>{1})) ==
        std::vector<std::int64_t>{MIN_INT64});
}

TEST_CASE("Money allocate keeps the currency of the total in every part")
{
  const auto parts = split(10, std::array<std::int64_t, 2>{1, 1});

  REQUIRE(parts.has_value());
  for (const auto& part : *parts) {
    CHECK(part.currency == nacar::currencies::USD);
  }
}

TEST_CASE("Money allocate handles the int64 limits with two equal weights")
{
  CHECK(minorsOf(split(MAX_INT64, std::array<std::int64_t, 2>{1, 1})) ==
        std::vector<std::int64_t>{TWO_TO_62, TWO_TO_62 - 1});
  CHECK(minorsOf(split(MIN_INT64, std::array<std::int64_t, 2>{1, 1})) ==
        std::vector<std::int64_t>{-TWO_TO_62, -TWO_TO_62});
}

TEST_CASE("Money allocate distributes a leftover at the int64 minimum")
{
  CHECK(minorsOf(split(MIN_INT64, std::array<std::int64_t, 2>{1, 2})) ==
        std::vector<std::int64_t>{-3074457345618258603LL,
                                  -6148914691236517205LL});
}

TEST_CASE("Money allocate keeps a 128-bit intermediate exact for huge weights")
{
  const auto halfMax = std::int64_t{4611686018427387903};

  CHECK(minorsOf(
            split(MAX_INT64, std::array<std::int64_t, 2>{halfMax, halfMax})) ==
        std::vector<std::int64_t>{TWO_TO_62, TWO_TO_62 - 1});
}

TEST_CASE("Money allocate rejects an empty list of weights")
{
  expectInvalidWeights(
      nacar::allocate(usd(100), std::span<const std::int64_t>{}));
}

TEST_CASE("Money allocate rejects a negative weight")
{
  expectInvalidWeights(split(100, std::array<std::int64_t, 2>{1, -1}));
  expectInvalidWeights(split(100, std::array<std::int64_t, 1>{-1}));
  expectInvalidWeights(split(100, std::array<std::int64_t, 2>{MIN_INT64, 1}));
}

TEST_CASE("Money allocate rejects weights that sum to zero")
{
  expectInvalidWeights(split(100, std::array<std::int64_t, 1>{0}));
  expectInvalidWeights(split(100, std::array<std::int64_t, 3>{0, 0, 0}));
  expectInvalidWeights(split(0, std::array<std::int64_t, 2>{0, 0}));
}

TEST_CASE("Money allocate reports a weight sum above int64 as overflow")
{
  const auto parts = split(100, std::array<std::int64_t, 2>{MAX_INT64, 1});

  REQUIRE(!parts.has_value());
  CHECK(nacar::is(parts.error(), nacar::money_errors::ARITHMETIC_OVERFLOW));
}

TEST_CASE(
    "Money allocate accepts a weight sum that is exactly the int64 maximum")
{
  CHECK(minorsOf(split(100, std::array<std::int64_t, 2>{MAX_INT64, 0})) ==
        std::vector<std::int64_t>{100, 0});
}

TEST_CASE("Money allocate reports two maximum weights as overflow")
{
  const auto parts =
      split(100, std::array<std::int64_t, 2>{MAX_INT64, MAX_INT64});

  REQUIRE(!parts.has_value());
  CHECK(nacar::is(parts.error(), nacar::money_errors::ARITHMETIC_OVERFLOW));
}

TEST_CASE("Money allocate reports a negative weight before a sum overflow")
{
  expectInvalidWeights(
      split(100, std::array<std::int64_t, 3>{MAX_INT64, MAX_INT64, -1}));
}

TEST_CASE(
    "Money allocate parts always sum to the total for seeded random cases")
{
  auto generator = nacar::test::SeededRandom{20261214U};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 20000; ++caseIndex) {
    const auto amount = generator.between(-1000000000000LL, 1000000000000LL);
    auto weights = std::vector<std::int64_t>{};
    for (auto index = 0; index < static_cast<int>(generator.between(1, 8));
         ++index) {
      weights.push_back(generator.between(0, 1000));
    }
    auto sum = std::int64_t{0};
    for (const auto value : weights) {
      sum += value;
    }
    if (sum == 0) {
      continue;
    }

    const auto parts = nacar::allocate(usd(amount), weights);
    if (!parts.has_value()) {
      ++failures;
      continue;
    }
    auto partSum = std::int64_t{0};
    for (const auto& part : *parts) {
      partSum += part.minor;
    }
    if (partSum != amount || parts->size() != weights.size()) {
      ++failures;
    }
  }

  CHECK(failures == 0);
}

TEST_CASE("Money allocate shares differ from the exact proportion by less than "
          "one unit for seeded random cases")
{
  auto generator = nacar::test::SeededRandom{20261215U};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 20000; ++caseIndex) {
    const auto amount = generator.between(-1000000000000LL, 1000000000000LL);
    auto weights = std::vector<std::int64_t>{};
    for (auto index = 0; index < static_cast<int>(generator.between(1, 8));
         ++index) {
      weights.push_back(generator.between(0, 1000));
    }
    auto sum = std::int64_t{0};
    for (const auto value : weights) {
      sum += value;
    }
    if (sum == 0) {
      continue;
    }

    const auto parts = nacar::allocate(usd(amount), weights);
    if (!parts.has_value()) {
      ++failures;
      continue;
    }
    for (auto index = std::size_t{0}; index < weights.size(); ++index) {
      const auto exactScaled = amount * weights[index];
      const auto shareScaled = (*parts)[index].minor * sum;
      const auto difference = shareScaled - exactScaled;
      const auto magnitude = difference < 0 ? -difference : difference;
      if (magnitude >= sum) {
        ++failures;
      }
    }
  }

  CHECK(failures == 0);
}

TEST_CASE("Money allocate never flips the sign of a part against the total")
{
  auto generator = nacar::test::SeededRandom{20261216U};
  auto failures = std::size_t{0};

  for (auto caseIndex = 0; caseIndex < 5000; ++caseIndex) {
    const auto amount = generator.between(MIN_INT64, MAX_INT64);
    const auto weights =
        std::array<std::int64_t, 3>{generator.between(1, MAX_INT64 / 16),
                                    generator.between(1, MAX_INT64 / 16),
                                    generator.between(1, MAX_INT64 / 16)};

    const auto parts = nacar::allocate(usd(amount), weights);
    if (!parts.has_value()) {
      ++failures;
      continue;
    }
    auto partSum = std::int64_t{0};
    for (const auto& part : *parts) {
      const auto flipped = amount < 0 ? part.minor > 0 : part.minor < 0;
      if (flipped) {
        ++failures;
      }
      partSum += part.minor;
    }
    if (partSum != amount) {
      ++failures;
    }
  }

  CHECK(failures == 0);
}
