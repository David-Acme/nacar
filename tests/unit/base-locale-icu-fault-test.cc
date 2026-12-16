#include "base/locale/locale-icu.hxx"

#include <algorithm>
#include <array>
#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Char = char16_t;
using ErrorCode = std::int32_t;
using nacar::is;
using nacar::locale_errors::BACKEND_UNAVAILABLE;
using nacar::locale_errors::FORMAT_FAILED;

inline constexpr ErrorCode FAILURE_STATUS = 1;
inline constexpr ErrorCode OVERFLOW_STATUS = 15;
inline constexpr std::uint8_t VERSION_MAJOR = 78;
inline constexpr std::uint8_t VERSION_MINOR = 3;
inline constexpr std::size_t VERSION_BYTES = 4;
inline constexpr std::array<std::string_view, 17>
    ALL_SYMBOLS{"u_getVersion",
                "u_strToUTF8",
                "u_strFromUTF8",
                "udat_open",
                "udat_format",
                "udat_close",
                "udatpg_open",
                "udatpg_close",
                "udatpg_getBestPatternWithOptions",
                "unum_open",
                "unum_close",
                "unum_formatDecimal",
                "unum_setAttribute",
                "unum_setTextAttribute",
                "ulistfmt_openForType",
                "ulistfmt_close",
                "ulistfmt_format"};

enum class Fault : std::uint8_t
{
  none,
  fail,
  overflow
};

struct Plan
{
  std::string_view symbol;
  std::int32_t call = 0;
  Fault fault = Fault::none;
};

Plan& plan()
{
  static Plan value;
  return value;
}

std::map<std::string_view, std::int32_t>& calls()
{
  static std::map<std::string_view, std::int32_t> value;
  return value;
}

void arm(std::string_view symbol, std::int32_t call, Fault fault)
{
  calls().clear();
  plan() = Plan{.symbol = symbol, .call = call, .fault = fault};
}

Fault nextFault(std::string_view symbol)
{
  const auto count = ++calls()[symbol];
  if (symbol == plan().symbol && count == plan().call) {
    return plan().fault;
  }
  return Fault::none;
}

bool failed(std::string_view symbol, ErrorCode* status)
{
  if (nextFault(symbol) != Fault::fail) {
    return false;
  }
  *status = FAILURE_STATUS;
  return true;
}

void* handle()
{
  static int value = 0;
  return &value;
}

struct Output
{
  std::string_view symbol;
  std::string_view text;
  std::int32_t capacity = 0;
  ErrorCode* status = nullptr;
};

template <typename CharType>
std::int32_t emit(const Output& output, CharType* buffer)
{
  const auto length = static_cast<std::int32_t>(output.text.size());
  const auto fault = nextFault(output.symbol);
  if (fault == Fault::fail) {
    *output.status = FAILURE_STATUS;
    return 0;
  }
  if (fault == Fault::overflow || length > output.capacity) {
    *output.status = OVERFLOW_STATUS;
    return length;
  }
  std::ranges::transform(output.text, buffer, [](char value) {
    return static_cast<CharType>(value);
  });
  return length;
}

std::string asciiOf(const Char* source, std::int32_t length)
{
  auto text = std::string(static_cast<std::size_t>(length), '\0');
  std::ranges::transform(std::span{source, static_cast<std::size_t>(length)},
                         text.begin(),
                         [](Char value) { return static_cast<char>(value); });
  return text;
}

void fakeVersion(std::uint8_t* version)
{
  auto bytes = std::span{version, VERSION_BYTES};
  bytes[0] = VERSION_MAJOR;
  bytes[1] = VERSION_MINOR;
}

Char* fakeFromUtf8(Char* destination, std::int32_t capacity,
                   std::int32_t* length, const char* source,
                   std::int32_t sourceLength, ErrorCode* status)
{
  *length =
      emit(Output{.symbol = "u_strFromUTF8",
                  .text = std::string_view{source, static_cast<std::size_t>(
                                                       sourceLength)},
                  .capacity = capacity,
                  .status = status},
           destination);
  return destination;
}

char* fakeToUtf8(char* destination, std::int32_t capacity, std::int32_t* length,
                 const Char* source, std::int32_t sourceLength,
                 ErrorCode* status)
{
  const auto text = asciiOf(source, sourceLength);
  *length = emit(Output{.symbol = "u_strToUTF8",
                        .text = text,
                        .capacity = capacity,
                        .status = status},
                 destination);
  return destination;
}

void* fakeDateOpen(std::int32_t, std::int32_t, const char*, const Char*,
                   std::int32_t, const Char*, std::int32_t, ErrorCode* status)
{
  return failed("udat_open", status) ? nullptr : handle();
}

std::int32_t fakeDateFormat(const void*, double, Char* buffer,
                            std::int32_t capacity, void*, ErrorCode* status)
{
  return emit(Output{.symbol = "udat_format",
                     .text = "1/1/26",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void fakeDateClose(void*) {}

void* fakeGeneratorOpen(const char*, ErrorCode* status)
{
  return failed("udatpg_open", status) ? nullptr : handle();
}

void fakeGeneratorClose(void*) {}

std::int32_t fakeGeneratorBestPattern(void*, const Char*, std::int32_t,
                                      std::int32_t, Char* buffer,
                                      std::int32_t capacity, ErrorCode* status)
{
  return emit(Output{.symbol = "udatpg_getBestPatternWithOptions",
                     .text = "d/M/yy",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void* fakeNumberOpen(std::int32_t, const Char*, std::int32_t, const char*,
                     void*, ErrorCode* status)
{
  return failed("unum_open", status) ? nullptr : handle();
}

void fakeNumberClose(void*) {}

std::int32_t fakeNumberFormatDecimal(const void*, const char*, std::int32_t,
                                     Char* buffer, std::int32_t capacity, void*,
                                     ErrorCode* status)
{
  return emit(Output{.symbol = "unum_formatDecimal",
                     .text = "1.5",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void fakeNumberSetAttribute(void*, std::int32_t, std::int32_t) {}

void fakeNumberSetTextAttribute(void*, std::int32_t, const Char*, std::int32_t,
                                ErrorCode* status)
{
  failed("unum_setTextAttribute", status);
}

void* fakeListOpen(const char*, std::int32_t, std::int32_t, ErrorCode* status)
{
  return failed("ulistfmt_openForType", status) ? nullptr : handle();
}

void fakeListClose(void*) {}

std::int32_t fakeListFormat(const void*, const Char* const*,
                            const std::int32_t*, std::int32_t, Char* buffer,
                            std::int32_t capacity, ErrorCode* status)
{
  return emit(Output{.symbol = "ulistfmt_format",
                     .text = "a and b",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void* resolveFake(std::string_view name)
{
  const auto symbols = std::map<std::string_view, void*>{
      {"u_getVersion", std::bit_cast<void*>(&fakeVersion)},
      {"u_strToUTF8", std::bit_cast<void*>(&fakeToUtf8)},
      {"u_strFromUTF8", std::bit_cast<void*>(&fakeFromUtf8)},
      {"udat_open", std::bit_cast<void*>(&fakeDateOpen)},
      {"udat_format", std::bit_cast<void*>(&fakeDateFormat)},
      {"udat_close", std::bit_cast<void*>(&fakeDateClose)},
      {"udatpg_open", std::bit_cast<void*>(&fakeGeneratorOpen)},
      {"udatpg_close", std::bit_cast<void*>(&fakeGeneratorClose)},
      {"udatpg_getBestPatternWithOptions",
       std::bit_cast<void*>(&fakeGeneratorBestPattern)},
      {"unum_open", std::bit_cast<void*>(&fakeNumberOpen)},
      {"unum_close", std::bit_cast<void*>(&fakeNumberClose)},
      {"unum_formatDecimal", std::bit_cast<void*>(&fakeNumberFormatDecimal)},
      {"unum_setAttribute", std::bit_cast<void*>(&fakeNumberSetAttribute)},
      {"unum_setTextAttribute",
       std::bit_cast<void*>(&fakeNumberSetTextAttribute)},
      {"ulistfmt_openForType", std::bit_cast<void*>(&fakeListOpen)},
      {"ulistfmt_close", std::bit_cast<void*>(&fakeListClose)},
      {"ulistfmt_format", std::bit_cast<void*>(&fakeListFormat)},
  };
  const auto found = symbols.find(name);
  return found == symbols.end() ? nullptr : found->second;
}

nacar::icu::SymbolResolver resolverWithout(std::string_view missing)
{
  return [missing](std::string_view name) -> void* {
    return name == missing ? nullptr : resolveFake(name);
  };
}

class NoHandles final : public nacar::icu::LibraryHandles
{
};

nacar::LocaleFormatter fakeFormatter()
{
  auto backend = nacar::icu::openIcuBackend(resolverWithout(""),
                                            std::make_unique<NoHandles>());
  REQUIRE(backend.has_value());
  return nacar::LocaleFormatter{std::move(*backend)};
}

enum class Probe : std::uint8_t
{
  date,
  number,
  currency,
  list
};

struct Case
{
  std::string_view symbol;
  std::int32_t call = 1;
  Probe probe = Probe::date;
  std::string_view text;
};

nacar::Result<std::string> runProbe(Probe probe)
{
  const auto formatter = fakeFormatter();
  const auto locale = nacar::Locale{.tag = "en-US"};
  if (probe == Probe::date) {
    return formatter.formatDateTime(nacar::DateTimeRequest{
        .locale = locale,
        .date = std::chrono::year_month_day{std::chrono::year{2026},
                                            std::chrono::January,
                                            std::chrono::day{1}},
        .time = nacar::CivilTime{},
        .skeleton = "yMd"});
  }
  if (probe == Probe::number) {
    return formatter.formatNumber(
        nacar::NumberRequest{.locale = locale,
                             .value = nacar::DecimalValue{.mantissa = 15,
                                                          .scale = 1},
                             .minFractionDigits = 0,
                             .maxFractionDigits = 2,
                             .grouping = true});
  }
  if (probe == Probe::currency) {
    const auto usd = nacar::findCurrency("USD");
    auto amount = nacar::Money{};
    amount.minor = 150;
    amount.currency = *usd;
    return formatter.formatMoney(
        nacar::MoneyRequest{.locale = locale, .amount = amount});
  }
  const auto items = std::vector<std::string>{"a", "b"};
  return formatter.formatList(
      nacar::ListRequest{.locale = locale, .items = items});
}
}

TEST_CASE("the fake ICU library names the backend by the version it reports")
{
  arm("", 0, Fault::none);
  auto backend = nacar::icu::openIcuBackend(resolverWithout(""),
                                            std::make_unique<NoHandles>());
  REQUIRE(backend.has_value());
  CHECK((*backend)->name() == "icu 78.3");
  const auto formatter = nacar::LocaleFormatter{std::move(*backend)};
  CHECK(formatter.backendName() == "icu 78.3");
}

TEST_CASE("every ICU symbol the backend binds is required")
{
  for (const auto name : ALL_SYMBOLS) {
    auto backend = nacar::icu::openIcuBackend(resolverWithout(name),
                                              std::make_unique<NoHandles>());
    REQUIRE(!backend.has_value());
    CHECK(is(backend.error(), BACKEND_UNAVAILABLE));
  }
}

TEST_CASE("a failing ICU call is reported as a format failure")
{
  const auto cases = std::array{
      Case{.symbol = "u_strFromUTF8",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "u_strFromUTF8",
           .call = 2,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "udatpg_open",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "udatpg_getBestPatternWithOptions",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "udat_open", .call = 1, .probe = Probe::date, .text = ""},
      Case{.symbol = "udat_format",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::date,
           .text = ""},
      Case{.symbol = "unum_open",
           .call = 1,
           .probe = Probe::number,
           .text = ""},
      Case{.symbol = "unum_formatDecimal",
           .call = 1,
           .probe = Probe::number,
           .text = ""},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::number,
           .text = ""},
      Case{.symbol = "u_strFromUTF8",
           .call = 1,
           .probe = Probe::currency,
           .text = ""},
      Case{.symbol = "unum_setTextAttribute",
           .call = 1,
           .probe = Probe::currency,
           .text = ""},
      Case{.symbol = "unum_formatDecimal",
           .call = 1,
           .probe = Probe::currency,
           .text = ""},
      Case{.symbol = "ulistfmt_openForType",
           .call = 1,
           .probe = Probe::list,
           .text = ""},
      Case{.symbol = "u_strFromUTF8",
           .call = 2,
           .probe = Probe::list,
           .text = ""},
      Case{.symbol = "ulistfmt_format",
           .call = 1,
           .probe = Probe::list,
           .text = ""},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::list,
           .text = ""},
  };
  for (const auto& test : cases) {
    arm(test.symbol, test.call, Fault::fail);
    const auto result = runProbe(test.probe);
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), FORMAT_FAILED));
  }
}

TEST_CASE("a buffer that ICU reports as too small is retried and succeeds")
{
  const auto cases = std::array{
      Case{.symbol = "udatpg_getBestPatternWithOptions",
           .call = 1,
           .probe = Probe::date,
           .text = "1/1/26"},
      Case{.symbol = "udat_format",
           .call = 1,
           .probe = Probe::date,
           .text = "1/1/26"},
      Case{.symbol = "u_strToUTF8",
           .call = 1,
           .probe = Probe::date,
           .text = "1/1/26"},
      Case{.symbol = "u_strFromUTF8",
           .call = 1,
           .probe = Probe::currency,
           .text = "1.5"},
      Case{.symbol = "unum_formatDecimal",
           .call = 1,
           .probe = Probe::number,
           .text = "1.5"},
      Case{.symbol = "ulistfmt_format",
           .call = 1,
           .probe = Probe::list,
           .text = "a and b"},
  };
  for (const auto& test : cases) {
    arm(test.symbol, test.call, Fault::overflow);
    const auto result = runProbe(test.probe);
    REQUIRE(result.has_value());
    CHECK(*result == test.text);
  }
}

TEST_CASE("a formatter with no fault formats each probe")
{
  arm("", 0, Fault::none);
  CHECK(runProbe(Probe::date).value_or("") == "1/1/26");
  CHECK(runProbe(Probe::number).value_or("") == "1.5");
  CHECK(runProbe(Probe::list).value_or("") == "a and b");
}

TEST_CASE("a full formatter cache drops its entries and keeps formatting")
{
  arm("", 0, Fault::none);
  const auto formatter = fakeFormatter();
  const auto locale = nacar::Locale{.tag = "en-US"};
  for (std::int32_t minimum = 0; minimum <= 18; ++minimum) {
    for (std::int32_t maximum = minimum; maximum <= 18; ++maximum) {
      const auto result = formatter.formatNumber(
          nacar::NumberRequest{.locale = locale,
                               .value = nacar::DecimalValue{.mantissa = 15,
                                                            .scale = 1},
                               .minFractionDigits = minimum,
                               .maxFractionDigits = maximum,
                               .grouping = true});
      REQUIRE(result.has_value());
    }
  }
  CHECK(
      formatter
          .formatNumber(
              nacar::NumberRequest{.locale = locale,
                                   .value = nacar::DecimalValue{.mantissa = 15,
                                                                .scale = 1},
                                   .minFractionDigits = 0,
                                   .maxFractionDigits = 2,
                                   .grouping = true})
          .value_or("") == "1.5");
}

TEST_CASE("an empty list needs no ICU call")
{
  arm("", 0, Fault::none);
  const auto formatter = fakeFormatter();
  const auto items = std::vector<std::string>{};
  CHECK(formatter
            .formatList(
                nacar::ListRequest{.locale = nacar::Locale{.tag = "en-US"},
                                   .items = items})
            .value_or("unexpected") == "");
}
