#include "base/locale/locale-backend.hxx"
#include "base/locale/locale-platform.hxx"
#include "base/locale/locale-tag.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar
{
namespace
{
inline constexpr std::int32_t MAX_DIGITS = 18;
inline constexpr std::int32_t MIN_YEAR = 0;
inline constexpr std::int32_t MAX_YEAR = 9999;
inline constexpr std::int64_t HOURS_PER_DAY = 24;
inline constexpr std::string_view REJECTED_SKELETON_LETTERS = "sSAzZvVOXx";

bool isAsciiLetter(char value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

bool isSupportedSkeleton(std::string_view skeleton)
{
  return !skeleton.empty() && std::ranges::all_of(skeleton, [](char value) {
    return isAsciiLetter(value) &&
           REJECTED_SKELETON_LETTERS.find(value) == std::string_view::npos;
  });
}

bool validCalendarValue(const DateTimeRequest& request)
{
  const auto year = static_cast<std::int32_t>(request.date.year());
  return request.date.ok() && year >= MIN_YEAR && year <= MAX_YEAR &&
         request.time.hours() < std::chrono::hours{HOURS_PER_DAY};
}

bool validDigits(std::int32_t minimum, std::int32_t maximum)
{
  return minimum >= 0 && minimum <= maximum && maximum <= MAX_DIGITS;
}

Result<void> checkLocale(const Locale& locale)
{
  if (!locale_detail::canonicalLocale(locale.tag).has_value()) {
    return fail(locale_errors::INVALID_IDENTIFIER, locale.tag);
  }
  return {};
}

Result<void> checkNumber(const NumberRequest& request)
{
  if (auto check = checkLocale(request.locale); !check) {
    return check;
  }
  if (!validDigits(request.minFractionDigits, request.maxFractionDigits)) {
    return fail(locale_errors::INVALID_DIGITS);
  }
  if (request.value.scale < 0 || request.value.scale > MAX_DIGITS) {
    return fail(locale_errors::INVALID_DECIMAL);
  }
  return {};
}
}

Result<Locale> parseLocale(std::string_view tag)
{
  auto canonical = locale_detail::canonicalLocale(tag);
  if (!canonical) {
    return tl::unexpected{canonical.error()};
  }
  return Locale{.tag = std::move(*canonical)};
}

Result<std::string> decimalText(DecimalValue value)
{
  if (value.scale < 0 || value.scale > MAX_DIGITS) {
    return fail(locale_errors::INVALID_DECIMAL);
  }
  const auto negative = value.mantissa < 0;
  const auto magnitude =
      negative ? std::uint64_t{0} - static_cast<std::uint64_t>(value.mantissa)
               : static_cast<std::uint64_t>(value.mantissa);
  auto digits = std::to_string(magnitude);
  const auto scale = static_cast<std::size_t>(value.scale);
  if (digits.size() <= scale) {
    digits.insert(0, scale - digits.size() + 1, '0');
  }
  if (scale > 0) {
    digits.insert(digits.size() - scale, 1, '.');
  }
  if (negative) {
    digits.insert(0, 1, '-');
  }
  return digits;
}

LocaleFormatter::LocaleFormatter(std::unique_ptr<LocaleBackend> backend)
    : backend_{std::move(backend)}
{
}

LocaleFormatter::LocaleFormatter(LocaleFormatter&&) noexcept = default;
LocaleFormatter&
LocaleFormatter::operator=(LocaleFormatter&&) noexcept = default;
LocaleFormatter::~LocaleFormatter() = default;

std::string_view LocaleFormatter::backendName() const
{
  return backend_->name();
}

Result<std::string>
LocaleFormatter::formatDateTime(const DateTimeRequest& request) const
{
  if (auto check = checkLocale(request.locale); !check) {
    return tl::unexpected{check.error()};
  }
  if (!isSupportedSkeleton(request.skeleton)) {
    return fail(locale_errors::UNSUPPORTED_SKELETON);
  }
  if (!validCalendarValue(request)) {
    return fail(locale_errors::INVALID_CALENDAR_VALUE);
  }
  return backend_->formatDateTime(request);
}

Result<std::string>
LocaleFormatter::formatInstant(const InstantRequest& request) const
{
  return formatDateTime(
      DateTimeRequest{.locale = request.locale,
                      .date = request.zone.dateOf(request.instant),
                      .time = request.zone.timeOf(request.instant),
                      .skeleton = request.skeleton});
}

Result<std::string>
LocaleFormatter::formatNumber(const NumberRequest& request) const
{
  if (auto check = checkNumber(request); !check) {
    return tl::unexpected{check.error()};
  }
  return backend_->formatNumber(request);
}

Result<std::string>
LocaleFormatter::formatPercent(const NumberRequest& request) const
{
  if (auto check = checkNumber(request); !check) {
    return tl::unexpected{check.error()};
  }
  return backend_->formatPercent(request);
}

Result<std::string>
LocaleFormatter::formatMoney(const MoneyRequest& request) const
{
  if (auto check = checkLocale(request.locale); !check) {
    return tl::unexpected{check.error()};
  }
  auto currency = findCurrency(request.amount.currency.code);
  if (!currency) {
    return tl::unexpected{currency.error()};
  }
  return backend_->formatMoney(
      MoneyRequest{.locale = request.locale,
                   .amount = Money{.minor = request.amount.minor,
                                   .currency = *currency}});
}

Result<std::string>
LocaleFormatter::formatList(const ListRequest& request) const
{
  if (auto check = checkLocale(request.locale); !check) {
    return tl::unexpected{check.error()};
  }
  return backend_->formatList(request);
}

Result<LocaleFormatter>
openSystemLocaleFormatterFrom(const SystemLibraryNames& names)
{
  auto backend = openPlatformBackend(names);
  if (!backend) {
    return tl::unexpected{backend.error()};
  }
  return LocaleFormatter{std::move(*backend)};
}

Result<LocaleFormatter> openSystemLocaleFormatter()
{
  return openSystemLocaleFormatterFrom(SystemLibraryNames{});
}

LocaleFormatter openInvariantLocaleFormatter()
{
  return LocaleFormatter{makeInvariantBackend()};
}
}
