#include "compiler/check/color-literal.hxx"
#include "property.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace
{
using nacar::check::classifyColor;
using nacar::check::ColorClass;
using nacar::test::SeededRandom;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;

constexpr auto PROPERTY_SEED = std::uint64_t{0xC0102E5};
constexpr auto HEX_ALPHABET = std::string_view{"0123456789abcdefABCDEF"};
constexpr auto OTHER_ALPHABET = std::string_view{"GgxyZ_ -#."};
constexpr auto MAX_DIGITS = std::size_t{10};
constexpr auto OTHER_ONE_IN = std::size_t{8};

struct Expected
{
  ColorClass cls = ColorClass::valid;
  std::uint32_t rgba = 0;
};

std::string generate(SeededRandom& random)
{
  auto text = std::string{"#"};
  const auto digits = random.below(MAX_DIGITS + 1);
  for (auto index = std::size_t{0}; index < digits; ++index) {
    const auto pool =
        random.below(OTHER_ONE_IN) == 0 ? OTHER_ALPHABET : HEX_ALPHABET;
    text.push_back(pool[random.below(pool.size())]);
  }
  return text;
}

bool isHex(char digit)
{
  return HEX_ALPHABET.find(digit) != std::string_view::npos;
}

Expected expectedOf(std::string_view text)
{
  const auto digits = text.substr(1);
  if (!std::all_of(digits.begin(), digits.end(), isHex)) {
    return Expected{.cls = ColorClass::notHex, .rgba = 0};
  }
  const auto size = digits.size();
  if (size != 3 && size != 4 && size != 6 && size != 8) {
    return Expected{.cls = ColorClass::digitCount, .rgba = 0};
  }
  auto expanded = std::string{};
  if (size == 3 || size == 4) {
    for (const auto digit : digits) {
      expanded.push_back(digit);
      expanded.push_back(digit);
    }
  }
  else {
    expanded = std::string{digits};
  }
  if (size == 3 || size == 6) {
    expanded += "FF";
  }
  return Expected{.cls = ColorClass::valid,
                  .rgba = static_cast<std::uint32_t>(
                      std::stoul(expanded, nullptr, 16))};
}

std::string recase(std::string text, bool upper)
{
  for (auto& character : text) {
    const auto plain = static_cast<unsigned char>(character);
    character =
        static_cast<char>(upper ? std::toupper(plain) : std::tolower(plain));
  }
  return text;
}

std::optional<std::string> check(const std::string& text)
{
  const auto expected = expectedOf(text);
  const auto actual = classifyColor(text);
  if (actual.cls != expected.cls ||
      (expected.cls == ColorClass::valid && actual.rgba != expected.rgba)) {
    return "literal " + text + " disagrees with the oracle";
  }
  for (const auto upper : {false, true}) {
    const auto changed = classifyColor(recase(text, upper));
    if (changed.cls != actual.cls || changed.rgba != actual.rgba) {
      return "changing the letter case of " + text + " changes its value";
    }
  }
  return std::nullopt;
}
}

TEST_CASE("colour literals agree with an independent oracle over random text",
          "[compiler-check][property]")
{
  checkProperty(
      PropertySpec{.name = "compiler-check colour literals",
                   .seed = PROPERTY_SEED,
                   .generate =
                       [](SeededRandom& random) { return generate(random); },
                   .check =
                       [](const std::string& input) { return check(input); }});
}
