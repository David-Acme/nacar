#include "base/locale/locale-tag.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::is;
using nacar::PluralCategory;
using nacar::PluralOperands;
using nacar::Result;
using nacar::locale_errors::INVALID_IDENTIFIER;
using nacar::locale_errors::INVALID_OPERAND;

constexpr std::uint32_t MAX_EXPONENT = 18;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

bool allDigits(std::string_view text)
{
  return std::ranges::all_of(text, [](char value) {
    return value >= '0' && value <= '9';
  });
}

bool validOperands(const PluralOperands& operands)
{
  return !operands.integer.empty() && allDigits(operands.integer) &&
         allDigits(operands.fraction) && operands.exponent <= MAX_EXPONENT;
}

void checkLookup(const Result<PluralCategory>& category, bool localeValid,
                 bool operandsValid)
{
  if (category) {
    require(localeValid && operandsValid);
    return;
  }
  if (is(category.error(), INVALID_IDENTIFIER)) {
    require(!localeValid);
  }
  else {
    require(is(category.error(), INVALID_OPERAND) && localeValid &&
            !operandsValid);
  }
}

void checkLookups(std::string_view locale, bool localeValid,
                  const PluralOperands& operands)
{
  const auto operandsValid = validOperands(operands);
  checkLookup(nacar::cardinalCategory(locale, operands), localeValid,
              operandsValid);
  checkLookup(nacar::ordinalCategory(locale, operands), localeValid,
              operandsValid);
}

PluralOperands directOperands(std::string_view number)
{
  const auto exponent = number.empty()
                            ? std::uint32_t{0}
                            : static_cast<std::uint32_t>(
                                  static_cast<unsigned char>(number.front()));
  const auto body = number.empty() ? number : number.substr(1);
  const auto cut = body.size() / 2;
  return PluralOperands{.integer = std::string{body.substr(0, cut)},
                        .fraction = std::string{body.substr(cut)},
                        .exponent = exponent};
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto text = std::string_view{bytes};
  const auto split = text.find('\0');
  const auto locale = text.substr(0, split);
  const auto number = split == std::string_view::npos ? std::string_view{}
                                                      : text.substr(split + 1);

  const auto canonical = nacar::locale_detail::canonicalLocale(locale);
  const auto localeValid = canonical.has_value();
  if (canonical) {
    const auto again = nacar::locale_detail::canonicalLocale(*canonical);
    require(again.has_value() && *again == *canonical);
  }

  const auto parsed = nacar::parsePluralOperands(number);
  if (parsed) {
    require(validOperands(*parsed) &&
            (parsed->integer == "0" || parsed->integer.front() != '0'));
    checkLookups(locale, localeValid, *parsed);
  }
  checkLookups(locale, localeValid, directOperands(number));
  return 0;
}
