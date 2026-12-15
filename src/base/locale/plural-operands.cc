#include "base/locale/plural-operands.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <string>
#include <string_view>

namespace nacar
{
namespace
{
std::size_t leadingDigits(std::string_view text)
{
  return static_cast<std::size_t>(
      std::ranges::find_if_not(text,
                               [](char value) {
                                 return value >= '0' && value <= '9';
                               }) -
      text.begin());
}

bool isExponentMarker(char value)
{
  return value == 'c' || value == 'e';
}

std::string withoutLeadingZeros(std::string_view digits)
{
  const auto first = digits.find_first_not_of('0');
  return first == std::string_view::npos ? std::string{"0"}
                                         : std::string{digits.substr(first)};
}
}

namespace locale_detail
{
bool isValidOperands(const PluralOperands& operands)
{
  return !operands.integer.empty() &&
         leadingDigits(operands.integer) == operands.integer.size() &&
         leadingDigits(operands.fraction) == operands.fraction.size() &&
         operands.exponent <= MAX_EXPONENT;
}
}

Result<PluralOperands> parsePluralOperands(std::string_view text)
{
  auto rest = text;
  if (!rest.empty() && (rest.front() == '+' || rest.front() == '-')) {
    rest.remove_prefix(1);
  }
  const auto integerLength = leadingDigits(rest);
  if (integerLength == 0) {
    return fail(locale_errors::INVALID_OPERAND, std::string{text});
  }
  const auto integerDigits = std::string{rest.substr(0, integerLength)};
  rest.remove_prefix(integerLength);

  auto fraction = std::string{};
  if (!rest.empty() && rest.front() == '.') {
    rest.remove_prefix(1);
    const auto fractionLength = leadingDigits(rest);
    if (fractionLength == 0) {
      return fail(locale_errors::INVALID_OPERAND, std::string{text});
    }
    fraction = std::string{rest.substr(0, fractionLength)};
    rest.remove_prefix(fractionLength);
  }

  auto exponent = std::uint32_t{0};
  if (!rest.empty() && isExponentMarker(rest.front())) {
    rest.remove_prefix(1);
    const auto exponentLength = leadingDigits(rest);
    if (exponentLength == 0) {
      return fail(locale_errors::INVALID_OPERAND, std::string{text});
    }
    for (const auto digit : rest.substr(0, exponentLength)) {
      exponent = exponent * 10 + static_cast<std::uint32_t>(digit - '0');
      if (exponent > locale_detail::MAX_EXPONENT) {
        return fail(locale_errors::INVALID_OPERAND, std::string{text});
      }
    }
    rest.remove_prefix(exponentLength);
  }

  if (!rest.empty()) {
    return fail(locale_errors::INVALID_OPERAND, std::string{text});
  }

  const auto moved =
      std::min(static_cast<std::size_t>(exponent), fraction.size());
  const auto shiftedInteger =
      integerDigits + fraction.substr(0, moved) +
      std::string(static_cast<std::size_t>(exponent) - moved, '0');
  return PluralOperands{.integer = withoutLeadingZeros(shiftedInteger),
                        .fraction = fraction.substr(moved),
                        .exponent = exponent};
}
}
