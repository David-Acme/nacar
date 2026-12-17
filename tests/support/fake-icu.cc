#include "fake-icu.hxx"

#include "base/locale/locale-icu.hxx"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <icu-api.hxx>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace
{
using nacar::test::FakeIcuFault;
using nacar::test::FakeIcuPlan;

template <typename Function>
void* addressOf(Function* function)
{
  return std::bit_cast<void*>(std::bit_cast<std::uintptr_t>(function));
}

inline constexpr UErrorCode FAILURE_STATUS = static_cast<UErrorCode>(1);
inline constexpr UErrorCode OVERFLOW_STATUS = static_cast<UErrorCode>(15);
inline constexpr std::uint8_t VERSION_MAJOR = 78;
inline constexpr std::uint8_t VERSION_MINOR = 3;
inline constexpr std::size_t VERSION_BYTES = 4;

FakeIcuPlan& currentPlan()
{
  static FakeIcuPlan value;
  return value;
}

std::map<std::string_view, std::int32_t>& calls()
{
  static std::map<std::string_view, std::int32_t> value;
  return value;
}

std::string& numberLocale()
{
  static std::string value;
  return value;
}

inline constexpr std::array<const char*, 3> AVAILABLE_LOCALES{"en", "en_US",
                                                              "es_PE"};

FakeIcuFault nextFault(std::string_view symbol)
{
  const auto count = ++calls()[symbol];
  if (symbol == currentPlan().symbol && count == currentPlan().call) {
    return currentPlan().fault;
  }
  return FakeIcuFault::none;
}

bool failed(std::string_view symbol, UErrorCode* status)
{
  if (nextFault(symbol) != FakeIcuFault::fail) {
    return false;
  }
  *status = FAILURE_STATUS;
  return true;
}

template <typename Opaque>
Opaque* handle()
{
  static constexpr int HANDLE = 0;
  return std::bit_cast<Opaque*>(std::bit_cast<std::uintptr_t>(&HANDLE));
}

struct Output
{
  std::string_view symbol;
  std::string_view text;
  std::int32_t capacity = 0;
  UErrorCode* status = nullptr;
};

template <typename CharType>
std::int32_t emit(const Output& output, CharType* buffer)
{
  const auto length = static_cast<std::int32_t>(output.text.size());
  const auto fault = nextFault(output.symbol);
  if (fault == FakeIcuFault::fail) {
    *output.status = FAILURE_STATUS;
    return 0;
  }
  if (fault == FakeIcuFault::overflow || length > output.capacity) {
    *output.status = OVERFLOW_STATUS;
    return length;
  }
  std::ranges::transform(output.text, buffer, [](char value) {
    return static_cast<CharType>(value);
  });
  return length;
}

std::string asciiOf(const UChar* source, std::int32_t length)
{
  auto text = std::string(static_cast<std::size_t>(length), '\0');
  std::ranges::transform(std::span{source, static_cast<std::size_t>(length)},
                         text.begin(),
                         [](UChar value) { return static_cast<char>(value); });
  return text;
}
}

void u_getVersion(std::uint8_t* version)
{
  const auto bytes = std::span{version, VERSION_BYTES};
  bytes[0] = VERSION_MAJOR;
  bytes[1] = VERSION_MINOR;
}

UChar* u_strFromUTF8(UChar* destination, std::int32_t capacity,
                     std::int32_t* length, const char* source,
                     std::int32_t sourceLength, UErrorCode* status)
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

char* u_strToUTF8(char* destination, std::int32_t capacity,
                  std::int32_t* length, const UChar* source,
                  std::int32_t sourceLength, UErrorCode* status)
{
  const auto text = asciiOf(source, sourceLength);
  *length = emit(Output{.symbol = "u_strToUTF8",
                        .text = text,
                        .capacity = capacity,
                        .status = status},
                 destination);
  return destination;
}

UDateFormat* udat_open(UDateFormatStyle, UDateFormatStyle, const char*,
                       const UChar*, std::int32_t, const UChar*, std::int32_t,
                       UErrorCode* status)
{
  return failed("udat_open", status) ? nullptr : handle<UDateFormat>();
}

std::int32_t udat_format(const UDateFormat*, UDate, UChar* buffer,
                         std::int32_t capacity, UFieldPosition*,
                         UErrorCode* status)
{
  return emit(Output{.symbol = "udat_format",
                     .text = "1/1/26",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void udat_close(UDateFormat*) {}

UDateTimePatternGenerator* udatpg_open(const char*, UErrorCode* status)
{
  return failed("udatpg_open", status) ? nullptr
                                       : handle<UDateTimePatternGenerator>();
}

void udatpg_close(UDateTimePatternGenerator*) {}

std::int32_t udatpg_getBestPatternWithOptions(UDateTimePatternGenerator*,
                                              const UChar*, std::int32_t,
                                              UDateTimePatternMatchOptions,
                                              UChar* buffer,
                                              std::int32_t capacity,
                                              UErrorCode* status)
{
  return emit(Output{.symbol = "udatpg_getBestPatternWithOptions",
                     .text = "d/M/yy",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

UNumberFormat* unum_open(UNumberFormatStyle, const UChar*, std::int32_t,
                         const char* locale, UParseError*, UErrorCode* status)
{
  numberLocale() = locale;
  return failed("unum_open", status) ? nullptr : handle<UNumberFormat>();
}

std::int32_t uloc_countAvailable()
{
  return static_cast<std::int32_t>(AVAILABLE_LOCALES.size());
}

const char* uloc_getAvailable(std::int32_t index)
{
  return AVAILABLE_LOCALES.at(static_cast<std::size_t>(index));
}

void unum_close(UNumberFormat*) {}

std::int32_t unum_formatDecimal(const UNumberFormat*, const char*, std::int32_t,
                                UChar* buffer, std::int32_t capacity,
                                UFieldPosition*, UErrorCode* status)
{
  return emit(Output{.symbol = "unum_formatDecimal",
                     .text = "1.5",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void unum_setAttribute(UNumberFormat*, UNumberFormatAttribute, std::int32_t) {}

void unum_setTextAttribute(UNumberFormat*, UNumberFormatTextAttribute,
                           const UChar*, std::int32_t, UErrorCode* status)
{
  failed("unum_setTextAttribute", status);
}

UListFormatter* ulistfmt_openForType(const char*, UListFormatterType,
                                     UListFormatterWidth, UErrorCode* status)
{
  return failed("ulistfmt_openForType", status) ? nullptr
                                                : handle<UListFormatter>();
}

void ulistfmt_close(UListFormatter*) {}

std::int32_t ulistfmt_format(const UListFormatter*, const UChar* const*,
                             const std::int32_t*, std::int32_t, UChar* buffer,
                             std::int32_t capacity, UErrorCode* status)
{
  return emit(Output{.symbol = "ulistfmt_format",
                     .text = "a and b",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

namespace nacar::test
{
namespace
{
void* resolveFake(std::string_view name)
{
  const auto symbols = std::map<std::string_view, void*>{
      {"u_getVersion", addressOf(&u_getVersion)},
      {"u_strToUTF8", addressOf(&u_strToUTF8)},
      {"u_strFromUTF8", addressOf(&u_strFromUTF8)},
      {"udat_open", addressOf(&udat_open)},
      {"udat_format", addressOf(&udat_format)},
      {"udat_close", addressOf(&udat_close)},
      {"udatpg_open", addressOf(&udatpg_open)},
      {"udatpg_close", addressOf(&udatpg_close)},
      {"udatpg_getBestPatternWithOptions",
       addressOf(&udatpg_getBestPatternWithOptions)},
      {"unum_open", addressOf(&unum_open)},
      {"unum_close", addressOf(&unum_close)},
      {"unum_formatDecimal", addressOf(&unum_formatDecimal)},
      {"unum_setAttribute", addressOf(&unum_setAttribute)},
      {"unum_setTextAttribute", addressOf(&unum_setTextAttribute)},
      {"ulistfmt_openForType", addressOf(&ulistfmt_openForType)},
      {"ulistfmt_close", addressOf(&ulistfmt_close)},
      {"ulistfmt_format", addressOf(&ulistfmt_format)},
      {"uloc_countAvailable", addressOf(&uloc_countAvailable)},
      {"uloc_getAvailable", addressOf(&uloc_getAvailable)},
  };
  const auto found = symbols.find(name);
  return found == symbols.end() ? nullptr : found->second;
}

class NoHandles final : public icu::LibraryHandles
{
};
}

void armFakeIcu(const FakeIcuPlan& plan)
{
  calls().clear();
  currentPlan() = plan;
}

icu::SymbolResolver fakeIcuResolver(std::string_view missing)
{
  return [missing](std::string_view name) -> void* {
    return name == missing ? nullptr : resolveFake(name);
  };
}

std::unique_ptr<icu::LibraryHandles> fakeIcuHandles()
{
  return std::make_unique<NoHandles>();
}

std::string_view lastNumberLocale()
{
  return numberLocale();
}
}
