#include "base/locale/locale-tag.hxx"

#include <algorithm>
#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::locale_detail
{
namespace
{
constexpr std::size_t MIN_LANGUAGE_LENGTH = 2;
constexpr std::size_t MAX_LANGUAGE_LENGTH = 8;
constexpr std::size_t SCRIPT_LENGTH = 4;
constexpr std::size_t REGION_LENGTH = 2;
constexpr std::size_t NUMERIC_REGION_LENGTH = 3;

bool isLetter(char value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

bool isDigit(char value)
{
  return value >= '0' && value <= '9';
}

bool allLetters(std::string_view text)
{
  return std::ranges::all_of(text, isLetter);
}

bool allDigits(std::string_view text)
{
  return std::ranges::all_of(text, isDigit);
}

bool isLanguage(std::string_view subtag)
{
  return subtag.size() >= MIN_LANGUAGE_LENGTH &&
         subtag.size() <= MAX_LANGUAGE_LENGTH && allLetters(subtag);
}

bool isScript(std::string_view subtag)
{
  return subtag.size() == SCRIPT_LENGTH && allLetters(subtag);
}

bool isRegion(std::string_view subtag)
{
  return (subtag.size() == REGION_LENGTH && allLetters(subtag)) ||
         (subtag.size() == NUMERIC_REGION_LENGTH && allDigits(subtag));
}

char asciiUpper(char value)
{
  return (value >= 'a' && value <= 'z') ? static_cast<char>(value - 'a' + 'A')
                                        : value;
}

char asciiLower(char value)
{
  return (value >= 'A' && value <= 'Z') ? static_cast<char>(value - 'A' + 'a')
                                        : value;
}

std::string upperCase(std::string_view subtag)
{
  auto result = std::string{subtag};
  std::ranges::transform(result, result.begin(), asciiUpper);
  return result;
}

std::string lowerCase(std::string_view subtag)
{
  auto result = std::string{subtag};
  std::ranges::transform(result, result.begin(), asciiLower);
  return result;
}

std::string titleCase(std::string_view subtag)
{
  auto result = lowerCase(subtag);
  result.front() = asciiUpper(result.front());
  return result;
}

std::vector<std::string_view> splitSubtags(std::string_view locale)
{
  auto subtags = std::vector<std::string_view>{};
  auto rest = locale;
  while (true) {
    const auto separator = rest.find_first_of("-_");
    subtags.push_back(rest.substr(0, separator));
    if (separator == std::string_view::npos) {
      return subtags;
    }
    rest.remove_prefix(separator + 1);
  }
}
}

Result<std::string> canonicalLocale(std::string_view locale)
{
  const auto subtags = splitSubtags(locale);
  auto index = std::size_t{0};
  if (index == subtags.size() || !isLanguage(subtags[index])) {
    return fail(locale_errors::INVALID_IDENTIFIER, std::string{locale});
  }
  auto canonical = lowerCase(subtags[index]);
  ++index;
  if (index < subtags.size() && isScript(subtags[index])) {
    canonical += '-';
    canonical += titleCase(subtags[index]);
    ++index;
  }
  if (index < subtags.size() && isRegion(subtags[index])) {
    canonical += '-';
    canonical += upperCase(subtags[index]);
    ++index;
  }
  if (index != subtags.size()) {
    return fail(locale_errors::INVALID_IDENTIFIER, std::string{locale});
  }
  return canonical;
}
}
