#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/currency.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar
{
struct Money
{
  std::int64_t minor{};
  Currency currency;

  friend bool operator==(const Money&, const Money&) = default;
};

struct Ratio
{
  std::int64_t numerator;
  std::int64_t denominator;
};

Result<Money> add(Money left, Money right);
Result<Money> subtract(Money left, Money right);
Result<Money> negate(Money value);
Result<Money> multiply(Money value, Ratio ratio);
Result<std::vector<Money>> allocate(Money total,
                                    std::span<const std::int64_t> weights);
Result<Money> parseMoney(std::string_view text, Currency currency);
Result<std::string> formatMoneyPlain(Money value);
}
