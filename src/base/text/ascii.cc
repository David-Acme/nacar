#include <cstddef>
#include <nacar/base/text/ascii.hxx>
#include <string>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::string_view ASCII_WHITESPACE{" \t\n\v\f\r"};
constexpr char FIRST_UPPER = 'A';
constexpr char LAST_UPPER = 'Z';
constexpr char CASE_OFFSET = 'a' - 'A';

bool isAsciiWhitespace(char value)
{
  return ASCII_WHITESPACE.find(value) != std::string_view::npos;
}

char lowerAscii(char value)
{
  if (value < FIRST_UPPER || value > LAST_UPPER) {
    return value;
  }
  return static_cast<char>(value + CASE_OFFSET);
}
}

std::string_view trimAscii(std::string_view text)
{
  while (!text.empty() && isAsciiWhitespace(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && isAsciiWhitespace(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

bool equalsIgnoreAsciiCase(std::string_view left, std::string_view right)
{
  if (left.size() != right.size()) {
    return false;
  }
  for (auto index = std::size_t{0}; index < left.size(); ++index) {
    if (lowerAscii(left[index]) != lowerAscii(right[index])) {
      return false;
    }
  }
  return true;
}

std::string toLowerAscii(std::string_view text)
{
  auto out = std::string{};
  out.reserve(text.size());
  for (const auto character : text) {
    out.push_back(lowerAscii(character));
  }
  return out;
}
}
