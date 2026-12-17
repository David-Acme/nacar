#include "base/locale/locale-icu.hxx"

#include "base/locale/locale-backend.hxx"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <icu-api.hxx>
#include <map>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::icu
{
namespace
{
using Char = std::uint16_t;
using ErrorCode = UErrorCode;
using Date = double;
using DateFormat = UDateFormat;
using PatternGenerator = UDateTimePatternGenerator;
using NumberFormat = UNumberFormat;
using ListFormatter = UListFormatter;

inline constexpr ErrorCode OK_STATUS = static_cast<ErrorCode>(0);
inline constexpr ErrorCode BUFFER_OVERFLOW_STATUS = static_cast<ErrorCode>(15);
inline constexpr UDateFormatStyle DATE_PATTERN_STYLE =
    static_cast<UDateFormatStyle>(-2);
inline constexpr UDateTimePatternMatchOptions PATTERN_NO_OPTIONS =
    static_cast<UDateTimePatternMatchOptions>(0);
inline constexpr UNumberFormatStyle NUMBER_DECIMAL_STYLE =
    static_cast<UNumberFormatStyle>(1);
inline constexpr UNumberFormatStyle NUMBER_CURRENCY_STYLE =
    static_cast<UNumberFormatStyle>(2);
inline constexpr UNumberFormatStyle NUMBER_PERCENT_STYLE =
    static_cast<UNumberFormatStyle>(3);
inline constexpr UNumberFormatAttribute NUMBER_GROUPING_ATTRIBUTE =
    static_cast<UNumberFormatAttribute>(1);
inline constexpr UNumberFormatAttribute NUMBER_MAX_FRACTION_ATTRIBUTE =
    static_cast<UNumberFormatAttribute>(6);
inline constexpr UNumberFormatAttribute NUMBER_MIN_FRACTION_ATTRIBUTE =
    static_cast<UNumberFormatAttribute>(7);
inline constexpr UNumberFormatAttribute NUMBER_ROUNDING_MODE_ATTRIBUTE =
    static_cast<UNumberFormatAttribute>(11);
inline constexpr UNumberFormatTextAttribute NUMBER_CURRENCY_CODE_ATTRIBUTE =
    static_cast<UNumberFormatTextAttribute>(5);
inline constexpr std::int32_t ROUND_HALF_EVEN = 4;
inline constexpr UListFormatterType LIST_TYPE_CONJUNCTION =
    static_cast<UListFormatterType>(0);
inline constexpr UListFormatterType LIST_TYPE_DISJUNCTION =
    static_cast<UListFormatterType>(1);
inline constexpr UListFormatterType LIST_TYPE_UNITS =
    static_cast<UListFormatterType>(2);
inline constexpr UListFormatterWidth LIST_WIDTH_WIDE =
    static_cast<UListFormatterWidth>(0);

using VersionFn = void (*)(std::uint8_t*);
using DateOpenFn = DateFormat* (*)(UDateFormatStyle, UDateFormatStyle,
                                   const char*, const Char*, std::int32_t,
                                   const Char*, std::int32_t, ErrorCode*);
using DateFormatFn = std::int32_t (*)(const DateFormat*, Date, Char*,
                                      std::int32_t, UFieldPosition*,
                                      ErrorCode*);
using DateCloseFn = void (*)(DateFormat*);
using GeneratorOpenFn = PatternGenerator* (*)(const char*, ErrorCode*);
using GeneratorCloseFn = void (*)(PatternGenerator*);
using GeneratorBestPatternFn = std::int32_t (*)(PatternGenerator*, const Char*,
                                                std::int32_t,
                                                UDateTimePatternMatchOptions,
                                                Char*, std::int32_t,
                                                ErrorCode*);
using NumberOpenFn = NumberFormat* (*)(UNumberFormatStyle, const Char*,
                                       std::int32_t, const char*, UParseError*,
                                       ErrorCode*);
using NumberCloseFn = void (*)(NumberFormat*);
using NumberFormatDecimalFn = std::int32_t (*)(const NumberFormat*, const char*,
                                               std::int32_t, Char*,
                                               std::int32_t, UFieldPosition*,
                                               ErrorCode*);
using NumberSetAttributeFn = void (*)(NumberFormat*, UNumberFormatAttribute,
                                      std::int32_t);
using NumberSetTextAttributeFn = void (*)(NumberFormat*,
                                          UNumberFormatTextAttribute,
                                          const Char*, std::int32_t,
                                          ErrorCode*);
using ListOpenFn = ListFormatter* (*)(const char*, UListFormatterType,
                                      UListFormatterWidth, ErrorCode*);
using ListCloseFn = void (*)(ListFormatter*);
using ListFormatFn = std::int32_t (*)(const ListFormatter*, const Char* const*,
                                      const std::int32_t*, std::int32_t, Char*,
                                      std::int32_t, ErrorCode*);
using ToUtf8Fn = char* (*)(char*, std::int32_t, std::int32_t*, const Char*,
                           std::int32_t, ErrorCode*);
using FromUtf8Fn = Char* (*)(Char*, std::int32_t, std::int32_t*, const char*,
                             std::int32_t, ErrorCode*);
using CountAvailableFn = std::int32_t (*)();
using GetAvailableFn = const char* (*)(std::int32_t);

struct IcuApi
{
  std::unique_ptr<LibraryHandles> handles;
  std::string version;
  std::vector<std::string> languages;
  VersionFn getVersion = nullptr;
  DateOpenFn dateOpen = nullptr;
  DateFormatFn dateFormat = nullptr;
  DateCloseFn dateClose = nullptr;
  GeneratorOpenFn generatorOpen = nullptr;
  GeneratorCloseFn generatorClose = nullptr;
  GeneratorBestPatternFn generatorBestPattern = nullptr;
  NumberOpenFn numberOpen = nullptr;
  NumberCloseFn numberClose = nullptr;
  NumberFormatDecimalFn numberFormatDecimal = nullptr;
  NumberSetAttributeFn numberSetAttribute = nullptr;
  NumberSetTextAttributeFn numberSetTextAttribute = nullptr;
  ListOpenFn listOpen = nullptr;
  ListCloseFn listClose = nullptr;
  ListFormatFn listFormat = nullptr;
  ToUtf8Fn toUtf8 = nullptr;
  FromUtf8Fn fromUtf8 = nullptr;
  CountAvailableFn countAvailable = nullptr;
  GetAvailableFn getAvailable = nullptr;
};

}
}

namespace nacar
{
namespace
{
inline constexpr std::size_t START_CAPACITY = 64;
inline constexpr std::size_t MAX_CACHED_FORMATTERS = 64;
inline constexpr std::int64_t MS_PER_MINUTE = 60000;
inline constexpr std::int64_t MS_PER_DAY = 86400000;
inline constexpr std::int64_t MINUTES_PER_HOUR = 60;
inline constexpr std::string_view UTC_ZONE = "UTC";
inline constexpr std::string_view GREGORIAN_KEYWORD = "@calendar=gregorian";
inline constexpr std::string_view ROOT_LOCALE_ID = "root";

template <typename Owner>
using Owned = std::unique_ptr<Owner, void (*)(Owner*)>;

struct NumericStyle
{
  UNumberFormatStyle style = icu::NUMBER_DECIMAL_STYLE;
  std::string_view currency;
};

struct NumberFormatSpec
{
  std::string localeId;
  UNumberFormatStyle style = icu::NUMBER_DECIMAL_STYLE;
  std::int32_t minimumDigits = 0;
  std::int32_t maximumDigits = 0;
  bool grouping = true;
  std::string currency;
};

template <typename CharType>
struct BufferSpec
{
  CharType* buffer;
  std::int32_t capacity;
  std::int32_t* length;
  icu::ErrorCode* status;
};

template <typename CharType, typename Call>
Result<std::vector<CharType>> readBuffer(Call call)
{
  auto buffer = std::vector<CharType>(START_CAPACITY, CharType{});
  auto length = std::int32_t{0};
  auto status = icu::OK_STATUS;
  call(BufferSpec<CharType>{.buffer = buffer.data(),
                            .capacity =
                                static_cast<std::int32_t>(START_CAPACITY),
                            .length = &length,
                            .status = &status});
  if (status == icu::BUFFER_OVERFLOW_STATUS) {
    buffer.assign(static_cast<std::size_t>(length) + 1, CharType{});
    status = icu::OK_STATUS;
    call(BufferSpec<CharType>{.buffer = buffer.data(),
                              .capacity = length + 1,
                              .length = &length,
                              .status = &status});
  }
  if (status > icu::OK_STATUS) {
    return fail(locale_errors::FORMAT_FAILED,
                "ICU status " + std::to_string(status));
  }
  buffer.resize(static_cast<std::size_t>(length));
  return buffer;
}

template <typename Owner>
class FormatterCache
{
public:
  template <typename Open>
  Result<Owner*> get(std::string key, Open open)
  {
    if (const auto found = entries_.find(key); found != entries_.end()) {
      return found->second.get();
    }
    auto created = open();
    if (!created) {
      return tl::unexpected{created.error()};
    }
    if (entries_.size() >= MAX_CACHED_FORMATTERS) {
      entries_.clear();
    }
    return entries_.emplace(std::move(key), std::move(*created))
        .first->second.get();
  }

private:
  std::map<std::string, Owned<Owner>> entries_;
};

std::string languageOf(std::string_view id, char separator)
{
  auto language = std::string{id.substr(0, id.find(separator))};
  for (auto& value : language) {
    if (value >= 'A' && value <= 'Z') {
      value = static_cast<char>(value - 'A' + 'a');
    }
  }
  return language;
}

struct LocaleIdSpec
{
  const Locale& locale;
  std::string_view keyword;
  const std::vector<std::string>& languages;
};

std::string icuLocaleId(LocaleIdSpec spec)
{
  const auto [locale, keyword, languages] = spec;
  if (!std::ranges::binary_search(languages, languageOf(locale.tag, '-'))) {
    return std::string{ROOT_LOCALE_ID} + std::string{keyword};
  }
  auto id = locale.tag;
  for (auto& value : id) {
    if (value == '-') {
      value = '_';
    }
  }
  return id + std::string{keyword};
}

std::string numberKey(const NumberFormatSpec& spec)
{
  return spec.localeId + " " + std::to_string(spec.style) + " " +
         std::to_string(spec.minimumDigits) + " " +
         std::to_string(spec.maximumDigits) + " " +
         (spec.grouping ? "1" : "0") + " " + spec.currency;
}

std::int64_t wallMilliseconds(const DateTimeRequest& request)
{
  const auto days = static_cast<std::int64_t>(
      std::chrono::sys_days{request.date}.time_since_epoch().count());
  const auto minutes =
      static_cast<std::int64_t>(request.time.hours().count()) *
          MINUTES_PER_HOUR +
      static_cast<std::int64_t>(request.time.minutes().count());
  return days * MS_PER_DAY + minutes * MS_PER_MINUTE;
}

std::string statusText(icu::ErrorCode status)
{
  return "ICU status " + std::to_string(status);
}

Result<std::vector<icu::Char>> toUtf16(const icu::IcuApi& api,
                                       std::string_view text)
{
  return readBuffer<icu::Char>([&api, text](BufferSpec<icu::Char> target) {
    const auto [buffer, capacity, length, status] = target;
    api.fromUtf8(buffer, capacity, length, text.data(),
                 static_cast<std::int32_t>(text.size()), status);
  });
}

Result<std::string> toUtf8(const icu::IcuApi& api,
                           const std::vector<icu::Char>& text)
{
  auto bytes = readBuffer<char>([&api, &text](BufferSpec<char> target) {
    const auto [buffer, capacity, length, status] = target;
    api.toUtf8(buffer, capacity, length, text.data(),
               static_cast<std::int32_t>(text.size()), status);
  });
  if (!bytes) {
    return tl::unexpected{bytes.error()};
  }
  return std::string(bytes->begin(), bytes->end());
}

class IcuBackend final : public LocaleBackend
{
public:
  IcuBackend(icu::IcuApi api, std::string name)
      : api_{std::move(api)}, name_{std::move(name)}
  {
  }

  std::string_view name() const override { return name_; }

  Result<std::string>
  formatDateTime(const DateTimeRequest& request) const override
  {
    const auto localeId =
        icuLocaleId(LocaleIdSpec{.locale = request.locale,
                                 .keyword = GREGORIAN_KEYWORD,
                                 .languages = api_.languages});
    const auto format =
        dateFormats_.get(localeId + " " + std::string{request.skeleton},
                         [this, &localeId, &request] {
                           return openDateFormat(localeId, request.skeleton);
                         });
    if (!format) {
      return tl::unexpected{format.error()};
    }
    const auto handle = *format;
    const auto date = static_cast<icu::Date>(wallMilliseconds(request));
    auto text = readBuffer<icu::Char>(
        [this, handle, date](BufferSpec<icu::Char> target) {
          const auto [buffer, capacity, length, status] = target;
          *length =
              api_.dateFormat(handle, date, buffer, capacity, nullptr, status);
        });
    if (!text) {
      return tl::unexpected{text.error()};
    }
    return toUtf8(api_, *text);
  }

  Result<std::string> formatNumber(const NumberRequest& request) const override
  {
    return formatNumeric(request,
                         NumericStyle{.style = icu::NUMBER_DECIMAL_STYLE,
                                      .currency = {}});
  }

  Result<std::string> formatPercent(const NumberRequest& request) const override
  {
    return formatNumeric(request,
                         NumericStyle{.style = icu::NUMBER_PERCENT_STYLE,
                                      .currency = {}});
  }

  Result<std::string> formatMoney(const MoneyRequest& request) const override
  {
    const auto digits = request.amount.currency.minorUnits;
    return formatNumeric(
        NumberRequest{.locale = request.locale,
                      .value = DecimalValue{.mantissa = request.amount.minor,
                                            .scale = digits},
                      .minFractionDigits = digits,
                      .maxFractionDigits = digits,
                      .grouping = true},
        NumericStyle{.style = icu::NUMBER_CURRENCY_STYLE,
                     .currency = request.amount.currency.code});
  }

  Result<std::string> formatList(const ListRequest& request) const override
  {
    if (request.items.empty()) {
      return std::string{};
    }
    const auto localeId =
        icuLocaleId(LocaleIdSpec{.locale = request.locale,
                                 .keyword = "",
                                 .languages = api_.languages});
    const auto type =
        request.style == ListStyle::disjunction   ? icu::LIST_TYPE_DISJUNCTION
        : request.style == ListStyle::conjunction ? icu::LIST_TYPE_CONJUNCTION
                                                  : icu::LIST_TYPE_UNITS;
    const auto formatter =
        listFormatters_.get(localeId + " " + std::to_string(type),
                            [this, &localeId, type] {
                              return openListFormatter(localeId, type);
                            });
    if (!formatter) {
      return tl::unexpected{formatter.error()};
    }
    const auto handle = *formatter;
    auto items = std::vector<std::vector<icu::Char>>{};
    for (const auto& item : request.items) {
      auto converted = toUtf16(api_, item);
      if (!converted) {
        return tl::unexpected{converted.error()};
      }
      items.push_back(std::move(*converted));
    }
    auto pointers = std::vector<const icu::Char*>{};
    auto lengths = std::vector<std::int32_t>{};
    for (const auto& item : items) {
      pointers.push_back(item.data());
      lengths.push_back(static_cast<std::int32_t>(item.size()));
    }
    auto text = readBuffer<icu::Char>(
        [this, handle, &pointers, &lengths](BufferSpec<icu::Char> target) {
          const auto [buffer, capacity, length, status] = target;
          *length = api_.listFormat(handle, pointers.data(), lengths.data(),
                                    static_cast<std::int32_t>(pointers.size()),
                                    buffer, capacity, status);
        });
    if (!text) {
      return tl::unexpected{text.error()};
    }
    return toUtf8(api_, *text);
  }

private:
  Result<Owned<icu::DateFormat>> openDateFormat(const std::string& localeId,
                                                std::string_view skeleton) const
  {
    auto converted = toUtf16(api_, skeleton);
    if (!converted) {
      return tl::unexpected{converted.error()};
    }
    auto status = icu::OK_STATUS;
    const Owned<icu::PatternGenerator>
        generator{api_.generatorOpen(localeId.c_str(), &status),
                  api_.generatorClose};
    if (status > icu::OK_STATUS || !generator) {
      return fail(locale_errors::FORMAT_FAILED,
                  "udatpg_open " + statusText(status));
    }
    auto pattern = readBuffer<icu::Char>([this, &generator, &converted](
                                             BufferSpec<icu::Char> target) {
      const auto [buffer, capacity, length, error] = target;
      *length = api_.generatorBestPattern(generator.get(), converted->data(),
                                          static_cast<std::int32_t>(
                                              converted->size()),
                                          icu::PATTERN_NO_OPTIONS, buffer,
                                          capacity, error);
    });
    if (!pattern) {
      return tl::unexpected{pattern.error()};
    }
    auto zone = toUtf16(api_, UTC_ZONE);
    if (!zone) {
      return tl::unexpected{zone.error()};
    }
    status = icu::OK_STATUS;
    Owned<icu::DateFormat> format{
        api_.dateOpen(icu::DATE_PATTERN_STYLE, icu::DATE_PATTERN_STYLE,
                      localeId.c_str(), zone->data(),
                      static_cast<std::int32_t>(zone->size()), pattern->data(),
                      static_cast<std::int32_t>(pattern->size()), &status),
        api_.dateClose};
    if (status > icu::OK_STATUS || !format) {
      return fail(locale_errors::FORMAT_FAILED,
                  "udat_open " + statusText(status));
    }
    return format;
  }

  Result<Owned<icu::ListFormatter>>
  openListFormatter(const std::string& localeId, UListFormatterType type) const
  {
    auto status = icu::OK_STATUS;
    Owned<icu::ListFormatter> formatter{api_.listOpen(localeId.c_str(), type,
                                                      icu::LIST_WIDTH_WIDE,
                                                      &status),
                                        api_.listClose};
    if (status > icu::OK_STATUS || !formatter) {
      return fail(locale_errors::FORMAT_FAILED,
                  "ulistfmt_openForType " + statusText(status));
    }
    return formatter;
  }

  Result<Owned<icu::NumberFormat>>
  openNumberFormat(const NumberFormatSpec& spec) const
  {
    auto status = icu::OK_STATUS;
    Owned<icu::NumberFormat> format{api_.numberOpen(spec.style, nullptr, 0,
                                                    spec.localeId.c_str(),
                                                    nullptr, &status),
                                    api_.numberClose};
    if (status > icu::OK_STATUS || !format) {
      return fail(locale_errors::FORMAT_FAILED,
                  "unum_open " + statusText(status));
    }
    api_.numberSetAttribute(format.get(), icu::NUMBER_ROUNDING_MODE_ATTRIBUTE,
                            icu::ROUND_HALF_EVEN);
    api_.numberSetAttribute(format.get(), icu::NUMBER_MAX_FRACTION_ATTRIBUTE,
                            spec.maximumDigits);
    api_.numberSetAttribute(format.get(), icu::NUMBER_MIN_FRACTION_ATTRIBUTE,
                            spec.minimumDigits);
    api_.numberSetAttribute(format.get(), icu::NUMBER_GROUPING_ATTRIBUTE,
                            spec.grouping ? 1 : 0);
    if (!spec.currency.empty()) {
      auto code = toUtf16(api_, spec.currency);
      if (!code) {
        return tl::unexpected{code.error()};
      }
      api_.numberSetTextAttribute(format.get(),
                                  icu::NUMBER_CURRENCY_CODE_ATTRIBUTE,
                                  code->data(),
                                  static_cast<std::int32_t>(code->size()),
                                  &status);
      if (status > icu::OK_STATUS) {
        return fail(locale_errors::FORMAT_FAILED,
                    "unum_setTextAttribute " + statusText(status));
      }
    }
    return format;
  }

  Result<std::string> formatNumeric(const NumberRequest& request,
                                    const NumericStyle& style) const
  {
    const auto decimal = decimalText(request.value);
    const auto spec =
        NumberFormatSpec{.localeId = icuLocaleId(
                             LocaleIdSpec{.locale = request.locale,
                                          .keyword = "",
                                          .languages = api_.languages}),
                         .style = style.style,
                         .minimumDigits = request.minFractionDigits,
                         .maximumDigits = request.maxFractionDigits,
                         .grouping = request.grouping,
                         .currency = std::string{style.currency}};
    const auto format = numberFormats_.get(numberKey(spec), [this, &spec] {
      return openNumberFormat(spec);
    });
    if (!format) {
      return tl::unexpected{format.error()};
    }
    const auto handle = *format;
    auto text = readBuffer<icu::Char>([this, handle,
                                       &decimal](BufferSpec<icu::Char> target) {
      const auto [buffer, capacity, length, status] = target;
      *length =
          api_.numberFormatDecimal(handle, decimal.data(),
                                   static_cast<std::int32_t>(decimal.size()),
                                   buffer, capacity, nullptr, status);
    });
    if (!text) {
      return tl::unexpected{text.error()};
    }
    return toUtf8(api_, *text);
  }

  icu::IcuApi api_;
  std::string name_;
  mutable FormatterCache<icu::DateFormat> dateFormats_;
  mutable FormatterCache<icu::NumberFormat> numberFormats_;
  mutable FormatterCache<icu::ListFormatter> listFormatters_;
};
}

namespace icu
{
namespace
{
class SymbolBinder
{
public:
  explicit SymbolBinder(const SymbolResolver& resolve) : resolve_{resolve} {}

  template <typename Fn>
  bool bind(Fn& target, std::string_view name)
  {
    const auto address = resolve_(name);
    if (address == nullptr) {
      missing_ = std::string{name};
      return false;
    }
    target = std::bit_cast<Fn>(std::bit_cast<std::uintptr_t>(address));
    return true;
  }

  const std::string& missing() const { return missing_; }

private:
  const SymbolResolver& resolve_;
  std::string missing_;
};

Result<IcuApi> bindIcuApi(const SymbolResolver& resolve,
                          std::unique_ptr<LibraryHandles> handles)
{
  auto api = IcuApi{};
  auto binder = SymbolBinder{resolve};
  const auto bound =
      binder.bind(api.getVersion, "u_getVersion") &&
      binder.bind(api.toUtf8, "u_strToUTF8") &&
      binder.bind(api.fromUtf8, "u_strFromUTF8") &&
      binder.bind(api.dateOpen, "udat_open") &&
      binder.bind(api.dateFormat, "udat_format") &&
      binder.bind(api.dateClose, "udat_close") &&
      binder.bind(api.generatorOpen, "udatpg_open") &&
      binder.bind(api.generatorClose, "udatpg_close") &&
      binder.bind(api.generatorBestPattern,
                  "udatpg_getBestPatternWithOptions") &&
      binder.bind(api.numberOpen, "unum_open") &&
      binder.bind(api.numberClose, "unum_close") &&
      binder.bind(api.numberFormatDecimal, "unum_formatDecimal") &&
      binder.bind(api.numberSetAttribute, "unum_setAttribute") &&
      binder.bind(api.numberSetTextAttribute, "unum_setTextAttribute") &&
      binder.bind(api.listOpen, "ulistfmt_openForType") &&
      binder.bind(api.listClose, "ulistfmt_close") &&
      binder.bind(api.listFormat, "ulistfmt_format") &&
      binder.bind(api.countAvailable, "uloc_countAvailable") &&
      binder.bind(api.getAvailable, "uloc_getAvailable");
  if (!bound) {
    return fail(locale_errors::BACKEND_UNAVAILABLE,
                "missing ICU symbol " + binder.missing());
  }
  auto version = std::array<std::uint8_t, 4>{};
  api.getVersion(version.data());
  api.version = std::to_string(version[0]) + "." + std::to_string(version[1]);
  const auto available = api.countAvailable();
  for (auto index = std::int32_t{0}; index < available; ++index) {
    if (const auto* id = api.getAvailable(index); id != nullptr) {
      api.languages.push_back(languageOf(id, '_'));
    }
  }
  std::ranges::sort(api.languages);
  const auto [first, last] = std::ranges::unique(api.languages);
  api.languages.erase(first, last);
  api.handles = std::move(handles);
  return api;
}

}

Result<std::unique_ptr<LocaleBackend>>
openIcuBackend(const SymbolResolver& resolve,
               std::unique_ptr<LibraryHandles> handles)
{
  auto api = bindIcuApi(resolve, std::move(handles));
  if (!api) {
    return tl::unexpected{api.error()};
  }
  auto name = "icu " + api->version;
  return std::make_unique<IcuBackend>(std::move(*api), std::move(name));
}
}
}
