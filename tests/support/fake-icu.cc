#include "fake-icu.hxx"

#include "base/locale/locale-icu.hxx"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace nacar::test
{
namespace
{
template <typename Function>
void* addressOf(Function* function)
{
  return std::bit_cast<void*>(std::bit_cast<std::uintptr_t>(function));
}
using Char = char16_t;
using ErrorCode = std::int32_t;

inline constexpr ErrorCode FAILURE_STATUS = 1;
inline constexpr ErrorCode OVERFLOW_STATUS = 15;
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

bool failed(std::string_view symbol, ErrorCode* status)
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
  ErrorCode* status = nullptr;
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
  const auto bytes = std::span{version, VERSION_BYTES};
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

icu::DateFormatOpaque* fakeDateOpen(std::int32_t, std::int32_t, const char*,
                                    const Char*, std::int32_t, const Char*,
                                    std::int32_t, ErrorCode* status)
{
  return failed("udat_open", status) ? nullptr
                                     : handle<icu::DateFormatOpaque>();
}

std::int32_t fakeDateFormat(const icu::DateFormatOpaque*, double, Char* buffer,
                            std::int32_t capacity, void*, ErrorCode* status)
{
  return emit(Output{.symbol = "udat_format",
                     .text = "1/1/26",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void fakeDateClose(icu::DateFormatOpaque*) {}

icu::PatternGeneratorOpaque* fakeGeneratorOpen(const char*, ErrorCode* status)
{
  return failed("udatpg_open", status) ? nullptr
                                       : handle<icu::PatternGeneratorOpaque>();
}

void fakeGeneratorClose(icu::PatternGeneratorOpaque*) {}

std::int32_t fakeGeneratorBestPattern(icu::PatternGeneratorOpaque*, const Char*,
                                      std::int32_t, std::int32_t, Char* buffer,
                                      std::int32_t capacity, ErrorCode* status)
{
  return emit(Output{.symbol = "udatpg_getBestPatternWithOptions",
                     .text = "d/M/yy",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

icu::NumberFormatOpaque* fakeNumberOpen(std::int32_t, const Char*, std::int32_t,
                                        const char* locale, void*,
                                        ErrorCode* status)
{
  numberLocale() = locale;
  return failed("unum_open", status) ? nullptr
                                     : handle<icu::NumberFormatOpaque>();
}

std::int32_t fakeCountAvailable()
{
  return static_cast<std::int32_t>(AVAILABLE_LOCALES.size());
}

const char* fakeGetAvailable(std::int32_t index)
{
  return AVAILABLE_LOCALES.at(static_cast<std::size_t>(index));
}

void fakeNumberClose(icu::NumberFormatOpaque*) {}

std::int32_t fakeNumberFormatDecimal(const icu::NumberFormatOpaque*,
                                     const char*, std::int32_t, Char* buffer,
                                     std::int32_t capacity, void*,
                                     ErrorCode* status)
{
  return emit(Output{.symbol = "unum_formatDecimal",
                     .text = "1.5",
                     .capacity = capacity,
                     .status = status},
              buffer);
}

void fakeNumberSetAttribute(icu::NumberFormatOpaque*, std::int32_t,
                            std::int32_t)
{
}

void fakeNumberSetTextAttribute(icu::NumberFormatOpaque*, std::int32_t,
                                const Char*, std::int32_t, ErrorCode* status)
{
  failed("unum_setTextAttribute", status);
}

icu::ListFormatterOpaque* fakeListOpen(const char*, std::int32_t, std::int32_t,
                                       ErrorCode* status)
{
  return failed("ulistfmt_openForType", status)
             ? nullptr
             : handle<icu::ListFormatterOpaque>();
}

void fakeListClose(icu::ListFormatterOpaque*) {}

std::int32_t fakeListFormat(const icu::ListFormatterOpaque*, const Char* const*,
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
      {"u_getVersion", addressOf(&fakeVersion)},
      {"u_strToUTF8", addressOf(&fakeToUtf8)},
      {"u_strFromUTF8", addressOf(&fakeFromUtf8)},
      {"udat_open", addressOf(&fakeDateOpen)},
      {"udat_format", addressOf(&fakeDateFormat)},
      {"udat_close", addressOf(&fakeDateClose)},
      {"udatpg_open", addressOf(&fakeGeneratorOpen)},
      {"udatpg_close", addressOf(&fakeGeneratorClose)},
      {"udatpg_getBestPatternWithOptions",
       addressOf(&fakeGeneratorBestPattern)},
      {"unum_open", addressOf(&fakeNumberOpen)},
      {"unum_close", addressOf(&fakeNumberClose)},
      {"unum_formatDecimal", addressOf(&fakeNumberFormatDecimal)},
      {"unum_setAttribute", addressOf(&fakeNumberSetAttribute)},
      {"unum_setTextAttribute", addressOf(&fakeNumberSetTextAttribute)},
      {"ulistfmt_openForType", addressOf(&fakeListOpen)},
      {"ulistfmt_close", addressOf(&fakeListClose)},
      {"ulistfmt_format", addressOf(&fakeListFormat)},
      {"uloc_countAvailable", addressOf(&fakeCountAvailable)},
      {"uloc_getAvailable", addressOf(&fakeGetAvailable)},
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
