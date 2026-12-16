#include "cli/manifest-rules.hxx"

#include "cli/cli-errors.hxx"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::cli
{
namespace
{
constexpr std::size_t YEAR_LENGTH = 4;
constexpr std::size_t CORE_VERSION_PARTS = 3;
constexpr std::size_t IOS_MIN_PARTS = 2;
constexpr std::size_t IOS_MAX_PARTS = 3;
constexpr std::uint64_t IOS_MINIMUM_MAJOR = 16;

bool isDigit(char value)
{
  return value >= '0' && value <= '9';
}

bool isLowerLetter(char value)
{
  return value >= 'a' && value <= 'z';
}

bool isLowerSegment(std::string_view segment)
{
  return !segment.empty() && isLowerLetter(segment.front()) &&
         std::ranges::all_of(segment, [](char value) {
           return isLowerLetter(value) || isDigit(value);
         });
}

bool isNumber(std::string_view text)
{
  return !text.empty() && std::ranges::all_of(text, isDigit) &&
         (text.size() == 1 || text.front() != '0');
}

std::vector<std::string_view> splitOnDots(std::string_view text)
{
  auto parts = std::vector<std::string_view>{};
  auto rest = text;
  while (true) {
    const auto dot = rest.find('.');
    parts.push_back(rest.substr(0, dot));
    if (dot == std::string_view::npos) {
      return parts;
    }
    rest.remove_prefix(dot + 1);
  }
}
}

const ErrorDefinition* ReverseDnsRule::check(std::string_view value) const
{
  const auto segments = splitOnDots(value);
  const auto valid =
      segments.size() >= 2 && std::ranges::all_of(segments, isLowerSegment);
  return valid ? nullptr : &cli_errors::INVALID_ID;
}

const ErrorDefinition* CoreVersionRule::check(std::string_view value) const
{
  const auto parts = splitOnDots(value);
  const auto valid = parts.size() == CORE_VERSION_PARTS &&
                     std::ranges::all_of(parts, isNumber);
  return valid ? nullptr : &cli_errors::INVALID_VERSION;
}

const ErrorDefinition* EditionRule::check(std::string_view value) const
{
  const auto valid =
      value.size() == YEAR_LENGTH && std::ranges::all_of(value, isDigit);
  return valid ? nullptr : &cli_errors::INVALID_EDITION;
}

const ErrorDefinition* PluginNameRule::check(std::string_view value) const
{
  const auto valid =
      !value.empty() && isLowerLetter(value.front()) &&
      std::ranges::all_of(value, [](char letter) {
        return isLowerLetter(letter) || isDigit(letter) || letter == '-';
      });
  return valid ? nullptr : &cli_errors::INVALID_PLUGIN_NAME;
}

const ErrorDefinition* IosVersionRule::check(std::string_view value) const
{
  const auto parts = splitOnDots(value);
  const auto shapeValid = parts.size() >= IOS_MIN_PARTS &&
                          parts.size() <= IOS_MAX_PARTS &&
                          std::ranges::all_of(parts, isNumber);
  if (!shapeValid) {
    return &cli_errors::INVALID_IOS_VERSION;
  }
  auto major = std::uint64_t{0};
  const auto& first = parts.front();
  const auto parsed =
      std::from_chars(first.data(), first.data() + first.size(), major);
  if (parsed.ec == std::errc::result_out_of_range) {
    return nullptr;
  }
  return major >= IOS_MINIMUM_MAJOR ? nullptr
                                    : &cli_errors::INVALID_IOS_VERSION;
}
}
