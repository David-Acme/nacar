#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/validate/rules.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <optional>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::uint8_t ASCII_MAX = 0x7F;
constexpr std::uint32_t CONTINUATION_BITS = 6;
constexpr std::uint8_t CONTINUATION_MASK = 0x3F;
constexpr std::size_t MAX_LOCAL_OCTETS = 64;
constexpr std::size_t MAX_LABEL_OCTETS = 63;
constexpr std::size_t MAX_ADDRESS_OCTETS = 254;
constexpr std::string_view LOCAL_SYMBOLS = ".!#$%&'*+/=?^_`{|}~-";

struct ByteRange
{
  std::uint8_t low;
  std::uint8_t high;
};

constexpr ByteRange ANY_CONTINUATION{.low = 0x80, .high = 0xBF};

struct LeadShape
{
  std::size_t length;
  std::uint8_t bits;
  ByteRange second;
};

struct Decoded
{
  std::size_t length;
  std::uint32_t value;
};

struct CodePointRange
{
  std::uint32_t first;
  std::uint32_t last;
};

constexpr auto WHITE_SPACE = std::array<CodePointRange, 10>{{
    {.first = 0x0009, .last = 0x000D},
    {.first = 0x0020, .last = 0x0020},
    {.first = 0x0085, .last = 0x0085},
    {.first = 0x00A0, .last = 0x00A0},
    {.first = 0x1680, .last = 0x1680},
    {.first = 0x2000, .last = 0x200A},
    {.first = 0x2028, .last = 0x2029},
    {.first = 0x202F, .last = 0x202F},
    {.first = 0x205F, .last = 0x205F},
    {.first = 0x3000, .last = 0x3000},
}};

LeadShape leadShape(std::uint8_t lead)
{
  if (lead >= 0xC2 && lead <= 0xDF) {
    return {.length = 2, .bits = 0x1F, .second = ANY_CONTINUATION};
  }
  if (lead == 0xE0) {
    return {.length = 3, .bits = 0x0F, .second = {.low = 0xA0, .high = 0xBF}};
  }
  if ((lead >= 0xE1 && lead <= 0xEC) || lead == 0xEE || lead == 0xEF) {
    return {.length = 3, .bits = 0x0F, .second = ANY_CONTINUATION};
  }
  if (lead == 0xED) {
    return {.length = 3, .bits = 0x0F, .second = {.low = 0x80, .high = 0x9F}};
  }
  if (lead == 0xF0) {
    return {.length = 4, .bits = 0x07, .second = {.low = 0x90, .high = 0xBF}};
  }
  if (lead >= 0xF1 && lead <= 0xF3) {
    return {.length = 4, .bits = 0x07, .second = ANY_CONTINUATION};
  }
  if (lead == 0xF4) {
    return {.length = 4, .bits = 0x07, .second = {.low = 0x80, .high = 0x8F}};
  }
  return {.length = 0, .bits = 0, .second = ANY_CONTINUATION};
}

Decoded decodeAt(std::string_view text, std::size_t index)
{
  const auto lead = static_cast<std::uint8_t>(text[index]);
  if (lead <= ASCII_MAX) {
    return {.length = 1, .value = lead};
  }
  const auto shape = leadShape(lead);
  if (shape.length == 0 || text.size() - index < shape.length) {
    return {.length = 0, .value = 0};
  }
  auto value = static_cast<std::uint32_t>(lead & shape.bits);
  for (auto offset = std::size_t{1}; offset < shape.length; ++offset) {
    const auto byte = static_cast<std::uint8_t>(text[index + offset]);
    const auto range = offset == 1 ? shape.second : ANY_CONTINUATION;
    if (byte < range.low || byte > range.high) {
      return {.length = 0, .value = 0};
    }
    value = (value << CONTINUATION_BITS) |
            static_cast<std::uint32_t>(byte & CONTINUATION_MASK);
  }
  return {.length = shape.length, .value = value};
}

bool isWhiteSpace(std::uint32_t value)
{
  return std::ranges::any_of(WHITE_SPACE, [value](const CodePointRange& range) {
    return value >= range.first && value <= range.last;
  });
}

struct TextScan
{
  std::size_t codePoints;
  bool blank;
};

std::optional<TextScan> scanText(std::string_view text)
{
  auto scan = TextScan{.codePoints = 0, .blank = true};
  auto index = std::size_t{0};
  while (index < text.size()) {
    const auto decoded = decodeAt(text, index);
    if (decoded.length == 0) {
      return std::nullopt;
    }
    scan.blank = scan.blank && isWhiteSpace(decoded.value);
    ++scan.codePoints;
    index += decoded.length;
  }
  return scan;
}

bool isAsciiLetterOrDigit(char value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
         (value >= '0' && value <= '9');
}

bool isLocalCharacter(char value)
{
  return isAsciiLetterOrDigit(value) ||
         LOCAL_SYMBOLS.find(value) != std::string_view::npos;
}

bool isLabel(std::string_view label)
{
  if (label.empty() || label.size() > MAX_LABEL_OCTETS) {
    return false;
  }
  if (!isAsciiLetterOrDigit(label.front()) ||
      !isAsciiLetterOrDigit(label.back())) {
    return false;
  }
  return std::ranges::all_of(label, [](char value) {
    return isAsciiLetterOrDigit(value) || value == '-';
  });
}

bool hasValidLabels(std::string_view domain)
{
  auto start = std::size_t{0};
  while (true) {
    const auto dot = domain.find('.', start);
    const auto end = dot == std::string_view::npos ? domain.size() : dot;
    if (!isLabel(domain.substr(start, end - start))) {
      return false;
    }
    if (dot == std::string_view::npos) {
      return true;
    }
    start = dot + 1;
  }
}

bool isDotString(std::string_view local)
{
  return !local.empty() && local.front() != '.' && local.back() != '.' &&
         local.find("..") == std::string_view::npos &&
         std::ranges::all_of(local, isLocalCharacter);
}

bool isValidEmail(std::string_view text)
{
  const auto at = text.find('@');
  if (text.size() > MAX_ADDRESS_OCTETS || at == std::string_view::npos) {
    return false;
  }
  const auto local = text.substr(0, at);
  const auto domain = text.substr(at + 1);
  return local.size() <= MAX_LOCAL_OCTETS && isDotString(local) &&
         domain.find('.') != std::string_view::npos && hasValidLabels(domain);
}
}

const ErrorDefinition* NotEmptyRule::check(std::string_view value) const
{
  return value.empty() ? &validate_errors::EMPTY : nullptr;
}

const ErrorDefinition* NotBlankRule::check(std::string_view value) const
{
  const auto scan = scanText(value);
  if (!scan) {
    return &validate_errors::INVALID_TEXT;
  }
  return scan->blank ? &validate_errors::BLANK : nullptr;
}

const ErrorDefinition* MinLengthRule::check(std::string_view value) const
{
  const auto scan = scanText(value);
  if (!scan) {
    return &validate_errors::INVALID_TEXT;
  }
  return scan->codePoints < minimum ? &validate_errors::TOO_SHORT : nullptr;
}

const ErrorDefinition* MaxLengthRule::check(std::string_view value) const
{
  const auto scan = scanText(value);
  if (!scan) {
    return &validate_errors::INVALID_TEXT;
  }
  return scan->codePoints > maximum ? &validate_errors::TOO_LONG : nullptr;
}

const ErrorDefinition* LengthRule::check(std::string_view value) const
{
  const auto scan = scanText(value);
  if (!scan) {
    return &validate_errors::INVALID_TEXT;
  }
  return scan->codePoints != expected ? &validate_errors::WRONG_LENGTH
                                      : nullptr;
}

const ErrorDefinition* EmailRule::check(std::string_view value) const
{
  return isValidEmail(value) ? nullptr : &validate_errors::INVALID_EMAIL;
}
}
