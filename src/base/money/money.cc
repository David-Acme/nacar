#include "base/money/wide-integer.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar
{
namespace
{
constexpr auto MAX_INT64 = std::numeric_limits<std::int64_t>::max();
constexpr auto MIN_INT64 = std::numeric_limits<std::int64_t>::min();
constexpr auto MAGNITUDE_OF_MIN = std::uint64_t{1} << 63U;
constexpr auto MAX_POSITIVE_MAGNITUDE = MAGNITUDE_OF_MIN - 1;
constexpr auto DECIMAL_BASE = std::uint64_t{10};
constexpr auto MAX_MINOR_UNITS = std::int32_t{18};

bool hasValidMinorUnits(Currency currency)
{
  return currency.minorUnits >= 0 && currency.minorUnits <= MAX_MINOR_UNITS;
}

std::uint64_t magnitudeOf(std::int64_t value)
{
  return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value)
                   : static_cast<std::uint64_t>(value);
}

std::uint64_t limitFor(bool negative)
{
  return negative ? MAGNITUDE_OF_MIN : MAX_POSITIVE_MAGNITUDE;
}

std::int64_t signedFrom(std::uint64_t magnitude, bool negative)
{
  return negative ? static_cast<std::int64_t>(std::uint64_t{0} - magnitude)
                  : static_cast<std::int64_t>(magnitude);
}

struct RoundHalfEvenSpec
{
  const wide::Division& division;
  std::uint64_t divisor = 0;
  bool negative = false;
  Currency currency;
};

Result<Money> roundHalfEven(RoundHalfEvenSpec spec)
{
  if (spec.division.quotient.high != 0 ||
      spec.division.quotient.low > MAGNITUDE_OF_MIN) {
    return fail(money_errors::ARITHMETIC_OVERFLOW);
  }
  const auto complement = spec.divisor - spec.division.remainder;
  const auto isTie = spec.division.remainder == complement;
  const auto isOdd = (spec.division.quotient.low & std::uint64_t{1}) != 0;
  const auto upward = spec.division.remainder > complement || (isTie && isOdd);
  const auto magnitude = spec.division.quotient.low +
                         (upward ? std::uint64_t{1} : std::uint64_t{0});
  if (magnitude > limitFor(spec.negative)) {
    return fail(money_errors::ARITHMETIC_OVERFLOW);
  }
  return Money{.minor = signedFrom(magnitude, spec.negative),
               .currency = spec.currency};
}

struct DigitAppendSpec
{
  std::uint64_t& magnitude;
  char digit;
  bool negative;
};

bool appendDigit(DigitAppendSpec spec)
{
  const auto digitValue = static_cast<std::uint64_t>(spec.digit - '0');
  if (spec.magnitude > (limitFor(spec.negative) - digitValue) / DECIMAL_BASE) {
    return false;
  }
  spec.magnitude = spec.magnitude * DECIMAL_BASE + digitValue;
  return true;
}

bool isDigits(std::string_view text)
{
  return !text.empty() && std::ranges::all_of(text, [](char character) {
    return character >= '0' && character <= '9';
  });
}
}

Result<Money> add(Money left, Money right)
{
  if (left.currency != right.currency) {
    return fail(money_errors::CURRENCY_MISMATCH);
  }
  if ((right.minor > 0 && left.minor > MAX_INT64 - right.minor) ||
      (right.minor < 0 && left.minor < MIN_INT64 - right.minor)) {
    return fail(money_errors::ARITHMETIC_OVERFLOW);
  }
  return Money{.minor = left.minor + right.minor, .currency = left.currency};
}

Result<Money> subtract(Money left, Money right)
{
  if (left.currency != right.currency) {
    return fail(money_errors::CURRENCY_MISMATCH);
  }
  if ((right.minor < 0 && left.minor > MAX_INT64 + right.minor) ||
      (right.minor > 0 && left.minor < MIN_INT64 + right.minor)) {
    return fail(money_errors::ARITHMETIC_OVERFLOW);
  }
  return Money{.minor = left.minor - right.minor, .currency = left.currency};
}

Result<Money> negate(Money value)
{
  if (value.minor == MIN_INT64) {
    return fail(money_errors::ARITHMETIC_OVERFLOW);
  }
  return Money{.minor = -value.minor, .currency = value.currency};
}

Result<Money> multiply(Money value, Ratio ratio)
{
  if (ratio.denominator <= 0) {
    return fail(money_errors::INVALID_RATIO);
  }
  const auto negative = (value.minor < 0) != (ratio.numerator < 0);
  const auto product =
      wide::multiply(magnitudeOf(value.minor), magnitudeOf(ratio.numerator));
  const auto divisor = static_cast<std::uint64_t>(ratio.denominator);
  const auto division = wide::divide(product, divisor);
  return roundHalfEven(RoundHalfEvenSpec{.division = division,
                                         .divisor = divisor,
                                         .negative = negative,
                                         .currency = value.currency});
}

Result<std::vector<Money>> allocate(Money total,
                                    std::span<const std::int64_t> weights)
{
  if (weights.empty() || std::ranges::any_of(weights, [](std::int64_t weight) {
        return weight < 0;
      })) {
    return fail(money_errors::INVALID_WEIGHTS);
  }
  auto sum = std::int64_t{0};
  for (const auto weight : weights) {
    if (weight > MAX_INT64 - sum) {
      return fail(money_errors::ARITHMETIC_OVERFLOW);
    }
    sum += weight;
  }
  if (sum == 0) {
    return fail(money_errors::INVALID_WEIGHTS);
  }

  const auto negative = total.minor < 0;
  const auto amount = magnitudeOf(total.minor);
  const auto divisor = static_cast<std::uint64_t>(sum);
  auto shares = std::vector<std::uint64_t>{};
  auto remainders = std::vector<std::uint64_t>{};
  auto distributed = std::uint64_t{0};
  for (const auto weight : weights) {
    const auto division =
        wide::divide(wide::multiply(amount, static_cast<std::uint64_t>(weight)),
                     divisor);
    shares.push_back(division.quotient.low);
    remainders.push_back(division.remainder);
    distributed += division.quotient.low;
  }

  const auto leftover = amount - distributed;
  auto order = std::vector<std::size_t>(weights.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::ranges::sort(order, [&remainders](std::size_t left, std::size_t right) {
    if (remainders[left] != remainders[right]) {
      return remainders[left] > remainders[right];
    }
    return left < right;
  });
  for (auto unit = std::uint64_t{0}; unit < leftover; ++unit) {
    ++shares[order[static_cast<std::size_t>(unit)]];
  }

  auto parts = std::vector<Money>{};
  parts.reserve(shares.size());
  for (const auto share : shares) {
    parts.push_back(Money{.minor = signedFrom(share, negative),
                          .currency = total.currency});
  }
  return parts;
}

Result<Money> parseMoney(std::string_view text, Currency currency)
{
  if (!hasValidMinorUnits(currency)) {
    return fail(money_errors::INVALID_CURRENCY);
  }
  const auto negative = text.starts_with('-');
  if (negative) {
    text.remove_prefix(1);
  }
  const auto point = text.find('.');
  const auto hasPoint = point != std::string_view::npos;
  const auto whole = text.substr(0, point);
  const auto fraction = hasPoint ? text.substr(point + 1) : std::string_view{};
  if (!isDigits(whole) || (hasPoint && !isDigits(fraction))) {
    return fail(money_errors::INVALID_AMOUNT);
  }
  const auto scale = static_cast<std::size_t>(currency.minorUnits);
  if (fraction.size() > scale) {
    return fail(money_errors::INVALID_AMOUNT);
  }

  auto digits = std::string{whole};
  digits += fraction;
  digits.append(scale - fraction.size(), '0');
  auto magnitude = std::uint64_t{0};
  for (const auto digit : digits) {
    if (!appendDigit(DigitAppendSpec{.magnitude = magnitude,
                                     .digit = digit,
                                     .negative = negative})) {
      return fail(money_errors::ARITHMETIC_OVERFLOW);
    }
  }
  return Money{.minor = signedFrom(magnitude, negative), .currency = currency};
}

Result<std::string> formatMoneyPlain(Money value)
{
  if (!hasValidMinorUnits(value.currency)) {
    return fail(money_errors::INVALID_CURRENCY);
  }
  const auto scale = static_cast<std::size_t>(value.currency.minorUnits);
  auto digits = std::to_string(magnitudeOf(value.minor));
  if (digits.size() <= scale) {
    digits.insert(0, scale + 1 - digits.size(), '0');
  }
  if (scale > 0) {
    digits.insert(digits.size() - scale, 1, '.');
  }
  return value.minor < 0 ? "-" + digits : digits;
}
}
