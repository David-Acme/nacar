#pragma once

#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <span>
#include <string>
#include <string_view>

namespace nacar
{
struct Locale
{
  std::string tag;

  friend bool operator==(const Locale&, const Locale&) = default;
};

Result<Locale> parseLocale(std::string_view tag);

struct DecimalValue
{
  std::int64_t mantissa = 0;
  std::int32_t scale = 0;

  friend bool operator==(const DecimalValue&, const DecimalValue&) = default;
};

enum class ListStyle : std::uint8_t
{
  conjunction,
  disjunction,
  unit
};

struct DateTimeRequest
{
  const Locale& locale;
  CivilDate date;
  CivilTime time;
  std::string_view skeleton;
};

struct InstantRequest
{
  const Locale& locale;
  const TimeZone& zone;
  Instant instant;
  std::string_view skeleton;
};

struct NumberRequest
{
  const Locale& locale;
  DecimalValue value;
  std::int32_t minFractionDigits = 0;
  std::int32_t maxFractionDigits = 0;
  bool grouping = true;
};

struct MoneyRequest
{
  const Locale& locale;
  Money amount;
};

struct ListRequest
{
  const Locale& locale;
  std::span<const std::string> items;
  ListStyle style = ListStyle::conjunction;
};

class LocaleBackend;

class LocaleFormatter
{
public:
  explicit LocaleFormatter(std::unique_ptr<LocaleBackend> backend);
  LocaleFormatter(const LocaleFormatter&) = delete;
  LocaleFormatter& operator=(const LocaleFormatter&) = delete;
  LocaleFormatter(LocaleFormatter&&) noexcept;
  LocaleFormatter& operator=(LocaleFormatter&&) noexcept;
  ~LocaleFormatter();

  std::string_view backendName() const;
  Result<std::string> formatDateTime(const DateTimeRequest& request) const;
  Result<std::string> formatInstant(const InstantRequest& request) const;
  Result<std::string> formatNumber(const NumberRequest& request) const;
  Result<std::string> formatPercent(const NumberRequest& request) const;
  Result<std::string> formatMoney(const MoneyRequest& request) const;
  Result<std::string> formatList(const ListRequest& request) const;

private:
  std::unique_ptr<LocaleBackend> backend_;
};

Result<LocaleFormatter> openSystemLocaleFormatter();
LocaleFormatter openInvariantLocaleFormatter();
}
