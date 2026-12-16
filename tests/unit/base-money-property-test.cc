#include "base/money/wide-integer.hxx"
#include "property-generators.hxx"
#include "property.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::test_support::checkProperty;
using nacar::test_support::edgeInt64;
using nacar::test_support::MAX_INT64;
using nacar::test_support::nonNegativeInt64;
using nacar::test_support::positiveInt64;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;
using nacar::test_support::randomCurrency;
using nacar::wide::Unsigned128;

constexpr auto MAGNITUDE_OF_MIN = std::uint64_t{1} << 63U;
constexpr auto MAX_POSITIVE_MAGNITUDE = MAGNITUDE_OF_MIN - 1U;
constexpr auto ADD_SEED = std::uint64_t{20261301};
constexpr auto SUBTRACT_SEED = std::uint64_t{20261302};
constexpr auto MULTIPLY_SEED = std::uint64_t{20261303};
constexpr auto ALLOCATE_SEED = std::uint64_t{20261304};
constexpr auto ROUND_TRIP_SEED = std::uint64_t{20261305};

nacar::Money money(std::int64_t minor, nacar::Currency currency)
{
  return nacar::Money{.minor = minor, .currency = currency};
}

std::string describe(nacar::Money value)
{
  return std::to_string(value.minor) + " " + std::string{value.currency.code} +
         " with " + std::to_string(value.currency.minorUnits) + " minor units";
}

std::uint64_t magnitudeOf(std::int64_t value)
{
  return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value)
                   : static_cast<std::uint64_t>(value);
}

std::int64_t wrapInt64(std::uint64_t value)
{
  return static_cast<std::int64_t>(value);
}

bool addOverflows(std::int64_t left, std::int64_t right)
{
  const auto leftBits = static_cast<std::uint64_t>(left);
  const auto rightBits = static_cast<std::uint64_t>(right);
  const auto wrapped = leftBits + rightBits;
  return (((leftBits ^ wrapped) & (rightBits ^ wrapped)) >> 63U) != 0;
}

bool subtractOverflows(std::int64_t left, std::int64_t right)
{
  const auto leftBits = static_cast<std::uint64_t>(left);
  const auto rightBits = static_cast<std::uint64_t>(right);
  const auto wrapped = leftBits - rightBits;
  return (((leftBits ^ rightBits) & (leftBits ^ wrapped)) >> 63U) != 0;
}

Unsigned128 plusUnsigned(Unsigned128 value, std::uint64_t addend)
{
  const auto low = value.low + addend;
  const auto carry = low < value.low ? std::uint64_t{1} : std::uint64_t{0};
  return Unsigned128{.high = value.high + carry, .low = low};
}

bool lessUnsigned(Unsigned128 left, Unsigned128 right)
{
  if (left.high != right.high) {
    return left.high < right.high;
  }
  return left.low < right.low;
}

struct ProductCase
{
  nacar::Money value;
  std::int64_t numerator = 0;
  std::int64_t denominator = 1;
};

std::optional<std::int64_t> roundedProduct(const ProductCase& input)
{
  const auto negative = (input.value.minor < 0) != (input.numerator < 0);
  const auto product = nacar::wide::multiply(magnitudeOf(input.value.minor),
                                             magnitudeOf(input.numerator));
  const auto divisor = static_cast<std::uint64_t>(input.denominator);
  const auto division = nacar::wide::divide(product, divisor);
  if (division.quotient.high != 0 || division.quotient.low > MAGNITUDE_OF_MIN) {
    return std::nullopt;
  }
  auto magnitude = division.quotient.low;
  const auto twice = division.remainder * 2U;
  if (twice > divisor || (twice == divisor && (magnitude % 2U) == 1U)) {
    magnitude += 1U;
  }
  const auto limit = negative ? MAGNITUDE_OF_MIN : MAX_POSITIVE_MAGNITUDE;
  if (magnitude > limit) {
    return std::nullopt;
  }
  return negative ? wrapInt64(std::uint64_t{0} - magnitude)
                  : wrapInt64(magnitude);
}

template <typename T>
bool failsWith(const nacar::Result<T>& result,
               const nacar::ErrorDefinition& definition)
{
  return !result.has_value() && nacar::is(result.error(), definition);
}

struct OperandCase
{
  nacar::Money left;
  nacar::Money right;
};

OperandCase randomOperands(Random& random)
{
  const auto currency = randomCurrency(random);
  const auto other = random.below(8) == 0 ? randomCurrency(random) : currency;
  return OperandCase{.left = money(edgeInt64(random), currency),
                     .right = money(edgeInt64(random), other)};
}

std::string describe(const OperandCase& input)
{
  return "left " + describe(input.left) + ", right " + describe(input.right);
}

std::optional<std::string> checkAdd(const OperandCase& input)
{
  const auto result = nacar::add(input.left, input.right);
  if (input.left.currency != input.right.currency) {
    if (!failsWith(result, nacar::money_errors::CURRENCY_MISMATCH)) {
      return "add of two currencies must report CURRENCY_MISMATCH: " +
             describe(input);
    }
    return std::nullopt;
  }
  if (addOverflows(input.left.minor, input.right.minor)) {
    if (!failsWith(result, nacar::money_errors::ARITHMETIC_OVERFLOW)) {
      return "add past the int64 range must report ARITHMETIC_OVERFLOW: " +
             describe(input);
    }
    return std::nullopt;
  }
  const auto expected =
      wrapInt64(static_cast<std::uint64_t>(input.left.minor) +
                static_cast<std::uint64_t>(input.right.minor));
  if (!result.has_value() || result->minor != expected ||
      result->currency != input.left.currency) {
    return "add must return the exact sum " + std::to_string(expected) + ": " +
           describe(input);
  }
  return std::nullopt;
}

std::optional<std::string> checkSubtract(const OperandCase& input)
{
  const auto result = nacar::subtract(input.left, input.right);
  if (input.left.currency != input.right.currency) {
    if (!failsWith(result, nacar::money_errors::CURRENCY_MISMATCH)) {
      return "subtract of two currencies must report CURRENCY_MISMATCH: " +
             describe(input);
    }
    return std::nullopt;
  }
  if (subtractOverflows(input.left.minor, input.right.minor)) {
    if (!failsWith(result, nacar::money_errors::ARITHMETIC_OVERFLOW)) {
      return "subtract past the int64 range must report ARITHMETIC_OVERFLOW: " +
             describe(input);
    }
    return std::nullopt;
  }
  const auto expected =
      wrapInt64(static_cast<std::uint64_t>(input.left.minor) -
                static_cast<std::uint64_t>(input.right.minor));
  if (!result.has_value() || result->minor != expected ||
      result->currency != input.left.currency) {
    return "subtract must return the exact difference " +
           std::to_string(expected) + ": " + describe(input);
  }
  return std::nullopt;
}

ProductCase randomProduct(Random& random)
{
  return ProductCase{.value = money(edgeInt64(random), randomCurrency(random)),
                     .numerator = edgeInt64(random),
                     .denominator = positiveInt64(random)};
}

std::string describe(const ProductCase& input)
{
  return describe(input.value) + " times " + std::to_string(input.numerator) +
         " over " + std::to_string(input.denominator);
}

std::optional<std::string> checkMultiply(const ProductCase& input)
{
  const auto result =
      nacar::multiply(input.value,
                      nacar::Ratio{.numerator = input.numerator,
                                   .denominator = input.denominator});
  const auto expected = roundedProduct(input);
  if (!expected) {
    if (!failsWith(result, nacar::money_errors::ARITHMETIC_OVERFLOW)) {
      return "multiply outside the int64 range must report "
             "ARITHMETIC_OVERFLOW: " +
             describe(input);
    }
    return std::nullopt;
  }
  if (!result.has_value() || result->minor != *expected ||
      result->currency != input.value.currency) {
    return "multiply must return the half-even product " +
           std::to_string(*expected) + ": " + describe(input);
  }
  return std::nullopt;
}

struct AllocateCase
{
  nacar::Money total;
  std::vector<std::int64_t> weights;
};

std::int64_t randomWeight(Random& random)
{
  const auto roll = random.below(8);
  if (roll < 3) {
    return static_cast<std::int64_t>(random.below(1000));
  }
  if (roll == 3) {
    return 0;
  }
  if (roll < 7) {
    return static_cast<std::int64_t>(
        static_cast<std::uint64_t>(nonNegativeInt64(random)) >> 1U);
  }
  return nonNegativeInt64(random);
}

AllocateCase randomAllocation(Random& random)
{
  const auto count = 1 + random.below(5);
  const auto equal = random.below(4) == 0;
  const auto shared = randomWeight(random);
  auto weights = std::vector<std::int64_t>{};
  for (auto index = std::size_t{0}; index < count; ++index) {
    weights.push_back(equal ? shared : randomWeight(random));
  }
  if (random.below(16) == 0) {
    weights[random.below(count)] = -positiveInt64(random);
  }
  return AllocateCase{.total = money(edgeInt64(random), randomCurrency(random)),
                      .weights = std::move(weights)};
}

std::string describe(const AllocateCase& input)
{
  auto text = describe(input.total) + " over weights";
  for (const auto weight : input.weights) {
    text += " " + std::to_string(weight);
  }
  return text;
}

std::optional<std::string> checkAllocate(const AllocateCase& input)
{
  const auto result = nacar::allocate(input.total, input.weights);
  const auto negative =
      std::ranges::any_of(input.weights,
                          [](std::int64_t weight) { return weight < 0; });
  if (input.weights.empty() || negative) {
    if (!failsWith(result, nacar::money_errors::INVALID_WEIGHTS)) {
      return "allocate with a negative or no weight must report "
             "INVALID_WEIGHTS: " +
             describe(input);
    }
    return std::nullopt;
  }
  auto sum = Unsigned128{};
  for (const auto weight : input.weights) {
    sum = plusUnsigned(sum, static_cast<std::uint64_t>(weight));
  }
  if (sum.high != 0 || sum.low > static_cast<std::uint64_t>(MAX_INT64)) {
    if (!failsWith(result, nacar::money_errors::ARITHMETIC_OVERFLOW)) {
      return "allocate with a weight sum past the int64 range must report "
             "ARITHMETIC_OVERFLOW: " +
             describe(input);
    }
    return std::nullopt;
  }
  const auto total = sum.low;
  if (total == 0) {
    if (!failsWith(result, nacar::money_errors::INVALID_WEIGHTS)) {
      return "allocate with weights that sum to zero must report "
             "INVALID_WEIGHTS: " +
             describe(input);
    }
    return std::nullopt;
  }
  if (!result.has_value()) {
    return "allocate with a valid sum must succeed: " + describe(input);
  }
  const auto& parts = *result;
  if (parts.size() != input.weights.size()) {
    return "allocate must return one part per weight: " + describe(input);
  }
  const auto amount = magnitudeOf(input.total.minor);
  const auto negativeTotal = input.total.minor < 0;
  auto distributed = std::uint64_t{0};
  for (auto index = std::size_t{0}; index < parts.size(); ++index) {
    const auto& part = parts[index];
    if (part.currency != input.total.currency ||
        (part.minor != 0 && (part.minor < 0) != negativeTotal)) {
      return "allocate parts must keep the currency and the sign of the "
             "total: " +
             describe(input);
    }
    const auto share = magnitudeOf(part.minor);
    distributed += share;
    const auto weight = static_cast<std::uint64_t>(input.weights[index]);
    const auto scaledShare = nacar::wide::multiply(share, total);
    const auto scaledExact = nacar::wide::multiply(amount, weight);
    const auto withinOneUnit =
        lessUnsigned(scaledShare, plusUnsigned(scaledExact, total)) &&
        lessUnsigned(scaledExact, plusUnsigned(scaledShare, total));
    if (!withinOneUnit) {
      return "allocate part " + std::to_string(index) +
             " must be within one minor unit of its exact share: " +
             describe(input);
    }
  }
  if (distributed != amount) {
    return "allocate parts must sum to the total: " + describe(input);
  }
  const auto equal =
      std::ranges::all_of(input.weights,
                          [first = input.weights.front()](std::int64_t weight) {
                            return weight == first;
                          });
  if (equal) {
    const auto [low, high] =
        std::ranges::minmax_element(parts, [](const nacar::Money& left,
                                              const nacar::Money& right) {
          return magnitudeOf(left.minor) < magnitudeOf(right.minor);
        });
    if (magnitudeOf(high->minor) - magnitudeOf(low->minor) > 1U) {
      return "allocate over equal weights must differ by at most one minor "
             "unit: " +
             describe(input);
    }
  }
  return std::nullopt;
}

struct RoundTripCase
{
  nacar::Money value;
};

std::optional<std::string> checkRoundTrip(const RoundTripCase& input)
{
  const auto text = nacar::formatMoneyPlain(input.value);
  if (!text.has_value()) {
    return "format must accept a currency with 0 to 18 minor units: " +
           describe(input.value);
  }
  const auto parsed = nacar::parseMoney(*text, input.value.currency);
  if (!parsed.has_value() || parsed->minor != input.value.minor ||
      parsed->currency != input.value.currency) {
    return "parse(format(x)) must be x for " + describe(input.value) +
           " formatted as '" + *text + "'";
  }
  return std::nullopt;
}
}

TEST_CASE("Money add returns the exact sum or ARITHMETIC_OVERFLOW for "
          "edge-biased operands")
{
  checkProperty(PropertySpec{.name = "money add",
                             .seed = ADD_SEED,
                             .generate = randomOperands,
                             .check = checkAdd});
}

TEST_CASE("Money subtract returns the exact difference or ARITHMETIC_OVERFLOW "
          "for edge-biased operands")
{
  checkProperty(PropertySpec{.name = "money subtract",
                             .seed = SUBTRACT_SEED,
                             .generate = randomOperands,
                             .check = checkSubtract});
}

TEST_CASE("Money multiply returns the half-even product or "
          "ARITHMETIC_OVERFLOW against a 128-bit oracle")
{
  checkProperty(PropertySpec{.name = "money multiply",
                             .seed = MULTIPLY_SEED,
                             .generate = randomProduct,
                             .check = checkMultiply});
}

TEST_CASE("Money allocate sums to the total and stays within one minor unit "
          "of each exact share")
{
  checkProperty(PropertySpec{.name = "money allocate",
                             .seed = ALLOCATE_SEED,
                             .generate = randomAllocation,
                             .check = checkAllocate});
}

TEST_CASE("Money parse reads back every formatted amount in every minor-unit "
          "scale")
{
  checkProperty(PropertySpec{.name = "money parse and format",
                             .seed = ROUND_TRIP_SEED,
                             .generate =
                                 [](Random& random) {
                                   return RoundTripCase{
                                       .value = money(edgeInt64(random),
                                                      randomCurrency(random))};
                                 },
                             .check = checkRoundTrip});
}
