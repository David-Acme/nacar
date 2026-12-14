#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/text/utf8.hxx>
#include <nacar/base/validate/rules.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <optional>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::size_t MAX_LOCAL_OCTETS = 64;
constexpr std::size_t MAX_LABEL_OCTETS = 63;
constexpr std::size_t MAX_ADDRESS_OCTETS = 254;
constexpr std::string_view LOCAL_SYMBOLS = ".!#$%&'*+/=?^_`{|}~-";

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
    const auto decoded = nacar::decodeUtf8(text.substr(index));
    if (!decoded) {
      return std::nullopt;
    }
    scan.blank = scan.blank && isWhiteSpace(decoded->value);
    ++scan.codePoints;
    index += decoded->size;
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
