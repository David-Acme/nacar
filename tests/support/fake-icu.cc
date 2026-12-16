#include "fake-icu.hxx"

#include <algorithm>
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
}
