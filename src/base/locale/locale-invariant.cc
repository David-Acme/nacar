#include "base/locale/locale-backend.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar
{
namespace
{
inline constexpr std::string_view DATE_LETTERS = "yMLdEGcQq";
inline constexpr std::string_view TIME_LETTERS = "hHKkm";
inline constexpr std::int32_t PERCENT_SCALE = 2;
inline constexpr std::size_t GROUP_SIZE = 3;
inline constexpr std::size_t DATE_YEAR_DIGITS = 4;

bool containsAny(std::string_view skeleton, std::string_view letters)
{
  return std::ranges::any_of(skeleton, [letters](char value) {
    return letters.find(value) != std::string_view::npos;
  });
}

std::string twoDigits(unsigned value)
{
  return value < 10 ? "0" + std::to_string(value) : std::to_string(value);
}

std::string isoDate(CivilDate date)
{
  const auto yearText = std::to_string(static_cast<int>(date.year()));
  return std::string(DATE_YEAR_DIGITS - yearText.size(), '0') + yearText + "-" +
         twoDigits(static_cast<unsigned>(date.month())) + "-" +
         twoDigits(static_cast<unsigned>(date.day()));
}

std::string isoTime(CivilTime time)
{
  return twoDigits(static_cast<unsigned>(time.hours().count())) + ":" +
         twoDigits(static_cast<unsigned>(time.minutes().count()));
}

std::string groupInteger(std::string_view digits)
{
  auto result = std::string{};
  for (std::size_t index = 0; index < digits.size(); ++index) {
    if (index > 0 && (digits.size() - index) % GROUP_SIZE == 0) {
      result.push_back(',');
    }
    result.push_back(digits[index]);
  }
  return result;
}

Result<DecimalValue> percentOf(DecimalValue value)
{
  if (value.scale >= PERCENT_SCALE) {
    return DecimalValue{.mantissa = value.mantissa,
                        .scale = value.scale - PERCENT_SCALE};
  }
  auto mantissa = value.mantissa;
  for (auto step = value.scale; step < PERCENT_SCALE; ++step) {
    if (mantissa > std::numeric_limits<std::int64_t>::max() / 10 ||
        mantissa < std::numeric_limits<std::int64_t>::min() / 10) {
      return fail(locale_errors::FORMAT_FAILED, "percent overflows 64 bits");
    }
    mantissa *= 10;
  }
  return DecimalValue{.mantissa = mantissa, .scale = 0};
}

struct ExactSpec
{
  DecimalValue value;
  std::int32_t minimum = 0;
  std::int32_t maximum = 0;
  bool grouping = false;
};

Result<std::string> formatExact(ExactSpec spec)
{
  auto text = decimalText(spec.value);
  auto sign = std::string{};
  if (text.front() == '-') {
    sign = "-";
    text.erase(0, 1);
  }
  const auto point = text.find('.');
  const auto integer =
      point == std::string::npos ? text : text.substr(0, point);
  auto fraction =
      point == std::string::npos ? std::string{} : text.substr(point + 1);
  while (fraction.size() > static_cast<std::size_t>(spec.minimum) &&
         fraction.back() == '0') {
    fraction.pop_back();
  }
  if (fraction.size() > static_cast<std::size_t>(spec.maximum)) {
    return fail(locale_errors::UNROUNDED_VALUE);
  }
  while (fraction.size() < static_cast<std::size_t>(spec.minimum)) {
    fraction.push_back('0');
  }
  auto result = sign + (spec.grouping ? groupInteger(integer) : integer);
  if (!fraction.empty()) {
    result += "." + fraction;
  }
  return result;
}

class InvariantBackend final : public LocaleBackend
{
public:
  std::string_view name() const override { return "invariant"; }

  Result<std::string>
  formatDateTime(const DateTimeRequest& request) const override
  {
    const auto hasDate = containsAny(request.skeleton, DATE_LETTERS) ||
                         !containsAny(request.skeleton, TIME_LETTERS);
    const auto hasTime = containsAny(request.skeleton, TIME_LETTERS);
    if (hasDate && hasTime) {
      return isoDate(request.date) + " " + isoTime(request.time);
    }
    return hasDate ? isoDate(request.date) : isoTime(request.time);
  }

  Result<std::string> formatNumber(const NumberRequest& request) const override
  {
    return formatExact(ExactSpec{.value = request.value,
                                 .minimum = request.minFractionDigits,
                                 .maximum = request.maxFractionDigits,
                                 .grouping = request.grouping});
  }

  Result<std::string> formatPercent(const NumberRequest& request) const override
  {
    auto percent = percentOf(request.value);
    if (!percent) {
      return tl::unexpected{percent.error()};
    }
    auto text = formatExact(ExactSpec{.value = *percent,
                                      .minimum = request.minFractionDigits,
                                      .maximum = request.maxFractionDigits,
                                      .grouping = request.grouping});
    if (!text) {
      return tl::unexpected{text.error()};
    }
    return *text + "%";
  }

  Result<std::string> formatMoney(const MoneyRequest& request) const override
  {
    const auto digits = request.amount.currency.minorUnits;
    return formatExact(
               ExactSpec{.value = DecimalValue{.mantissa = request.amount.minor,
                                               .scale = digits},
                         .minimum = digits,
                         .maximum = digits,
                         .grouping = true})
        .map([&request](const std::string& text) {
          return std::string{request.amount.currency.code} + " " + text;
        });
  }

  Result<std::string> formatList(const ListRequest& request) const override
  {
    const auto count = request.items.size();
    const auto word =
        request.style == ListStyle::conjunction   ? std::string{"and"}
        : request.style == ListStyle::disjunction ? std::string{"or"}
                                                  : std::string{};
    auto result = std::string{};
    for (std::size_t index = 0; index < count; ++index) {
      if (index > 0) {
        if (index + 1 == count && !word.empty()) {
          result += count == 2 ? " " : ", ";
          result += word + " ";
        }
        else {
          result += ", ";
        }
      }
      result += request.items[index];
    }
    return result;
  }
};
}

std::unique_ptr<LocaleBackend> makeInvariantBackend()
{
  return std::make_unique<InvariantBackend>();
}
}
