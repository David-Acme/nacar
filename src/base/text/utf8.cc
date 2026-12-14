#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::uint8_t ASCII_LIMIT = 0x80;
constexpr std::uint8_t CONTINUATION_MIN = 0x80;
constexpr std::uint8_t CONTINUATION_MAX = 0xBF;
constexpr std::uint8_t CONTINUATION_BITS = 0x3F;
constexpr unsigned int CONTINUATION_SHIFT = 6;
constexpr char32_t TWO_BYTE_LEAD = 0xC0;
constexpr char32_t THREE_BYTE_LEAD = 0xE0;
constexpr char32_t FOUR_BYTE_LEAD = 0xF0;
constexpr char32_t CONTINUATION_MARK = 0x80;
constexpr char32_t CONTINUATION_PAYLOAD = 0x3F;
constexpr char32_t TWO_BYTE_LIMIT = 0x800;
constexpr char32_t THREE_BYTE_LIMIT = 0x10000;
constexpr char32_t MAX_CODE_POINT = 0x10FFFF;
constexpr char32_t SURROGATE_MIN = 0xD800;
constexpr char32_t SURROGATE_MAX = 0xDFFF;

struct Sequence
{
  std::size_t size;
  std::uint8_t leadBits;
  std::uint8_t secondMin;
  std::uint8_t secondMax;
};

std::uint8_t byteAt(std::string_view text, std::size_t index)
{
  return static_cast<std::uint8_t>(text[index]);
}

std::optional<Sequence> sequenceFor(std::uint8_t lead)
{
  if (lead >= 0xC2 && lead <= 0xDF) {
    return Sequence{.size = 2,
                    .leadBits = 0x1F,
                    .secondMin = 0x80,
                    .secondMax = 0xBF};
  }
  if (lead == 0xE0) {
    return Sequence{.size = 3,
                    .leadBits = 0x0F,
                    .secondMin = 0xA0,
                    .secondMax = 0xBF};
  }
  if ((lead >= 0xE1 && lead <= 0xEC) || lead == 0xEE || lead == 0xEF) {
    return Sequence{.size = 3,
                    .leadBits = 0x0F,
                    .secondMin = 0x80,
                    .secondMax = 0xBF};
  }
  if (lead == 0xED) {
    return Sequence{.size = 3,
                    .leadBits = 0x0F,
                    .secondMin = 0x80,
                    .secondMax = 0x9F};
  }
  if (lead == 0xF0) {
    return Sequence{.size = 4,
                    .leadBits = 0x07,
                    .secondMin = 0x90,
                    .secondMax = 0xBF};
  }
  if (lead >= 0xF1 && lead <= 0xF3) {
    return Sequence{.size = 4,
                    .leadBits = 0x07,
                    .secondMin = 0x80,
                    .secondMax = 0xBF};
  }
  if (lead == 0xF4) {
    return Sequence{.size = 4,
                    .leadBits = 0x07,
                    .secondMin = 0x80,
                    .secondMax = 0x8F};
  }
  return std::nullopt;
}

char continuation(char32_t value, unsigned int shift)
{
  return static_cast<char>(CONTINUATION_MARK |
                           ((value >> shift) & CONTINUATION_PAYLOAD));
}
}

bool isValidUtf8(std::string_view text)
{
  while (!text.empty()) {
    const auto decoded = decodeUtf8(text);
    if (!decoded) {
      return false;
    }
    text.remove_prefix(decoded->size);
  }
  return true;
}

std::optional<DecodedCodePoint> decodeUtf8(std::string_view text)
{
  if (text.empty()) {
    return std::nullopt;
  }
  const auto lead = byteAt(text, 0);
  if (lead < ASCII_LIMIT) {
    return DecodedCodePoint{.value = lead, .size = 1};
  }
  const auto sequence = sequenceFor(lead);
  if (!sequence || text.size() < sequence->size) {
    return std::nullopt;
  }
  auto value = static_cast<char32_t>(lead & sequence->leadBits);
  for (auto index = std::size_t{1}; index < sequence->size; ++index) {
    const auto byte = byteAt(text, index);
    const auto low = index == 1 ? sequence->secondMin : CONTINUATION_MIN;
    const auto high = index == 1 ? sequence->secondMax : CONTINUATION_MAX;
    if (byte < low || byte > high) {
      return std::nullopt;
    }
    value = (value << CONTINUATION_SHIFT) |
            static_cast<char32_t>(byte & CONTINUATION_BITS);
  }
  return DecodedCodePoint{.value = value, .size = sequence->size};
}

std::size_t countCodePoints(std::string_view text)
{
  auto count = std::size_t{0};
  while (!text.empty()) {
    const auto decoded = decodeUtf8(text);
    text.remove_prefix(decoded ? decoded->size : 1);
    ++count;
  }
  return count;
}

Result<void> appendUtf8(std::string& out, char32_t value)
{
  if (value > MAX_CODE_POINT ||
      (value >= SURROGATE_MIN && value <= SURROGATE_MAX)) {
    return fail(text_errors::INVALID_CODE_POINT);
  }
  if (value < ASCII_LIMIT) {
    out.push_back(static_cast<char>(value));
  }
  else if (value < TWO_BYTE_LIMIT) {
    out.push_back(static_cast<char>(TWO_BYTE_LEAD | (value >> 6U)));
    out.push_back(continuation(value, 0));
  }
  else if (value < THREE_BYTE_LIMIT) {
    out.push_back(static_cast<char>(THREE_BYTE_LEAD | (value >> 12U)));
    out.push_back(continuation(value, 6));
    out.push_back(continuation(value, 0));
  }
  else {
    out.push_back(static_cast<char>(FOUR_BYTE_LEAD | (value >> 18U)));
    out.push_back(continuation(value, 12));
    out.push_back(continuation(value, 6));
    out.push_back(continuation(value, 0));
  }
  return {};
}
}
