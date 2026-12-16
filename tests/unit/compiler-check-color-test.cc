#include "compiler/check/color-literal.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace
{
using nacar::check::classifyColor;
using nacar::check::ColorClass;

void requireColor(std::string_view text, std::uint32_t rgba)
{
  INFO("literal " << text);
  const auto color = classifyColor(text);
  REQUIRE(color.cls == ColorClass::valid);
  CHECK(color.rgba == rgba);
}

void requireClass(std::string_view text, ColorClass cls)
{
  INFO("literal " << text);
  CHECK(classifyColor(text).cls == cls);
}
}

TEST_CASE("a six digit colour is red, green, blue and an opaque alpha",
          "[compiler-check][color]")
{
  requireColor("#F5F5F7", 0xF5F5F7FF);
  requireColor("#1d1d1f", 0x1D1D1FFF);
  requireColor("#000000", 0x000000FF);
  requireColor("#FFFFFF", 0xFFFFFFFF);
}

TEST_CASE("an eight digit colour carries its alpha in the last two digits",
          "[compiler-check][color]")
{
  requireColor("#00000000", 0x00000000);
  requireColor("#000000FF", 0x000000FF);
  requireColor("#12345678", 0x12345678);
  requireColor("#abcdefAB", 0xABCDEFAB);
}

TEST_CASE("a three digit colour repeats each digit and is opaque",
          "[compiler-check][color]")
{
  requireColor("#F00", 0xFF0000FF);
  requireColor("#18f", 0x1188FFFF);
  requireColor("#abc", 0xAABBCCFF);
}

TEST_CASE("a four digit colour repeats each digit, alpha included",
          "[compiler-check][color]")
{
  requireColor("#F00A", 0xFF0000AA);
  requireColor("#0000", 0x00000000);
  requireColor("#fedc", 0xFFEEDDCC);
}

TEST_CASE("a character after the hash that is not a hexadecimal digit is "
          "not hex",
          "[compiler-check][color]")
{
  requireClass("#GGG", ColorClass::notHex);
  requireClass("#GG", ColorClass::notHex);
  requireClass("#12345G", ColorClass::notHex);
  requireClass("#12_345", ColorClass::notHex);
  requireClass("#x12345", ColorClass::notHex);
}

TEST_CASE(
    "a hexadecimal colour with a wrong digit count is a digit count error",
    "[compiler-check][color]")
{
  requireClass("#", ColorClass::digitCount);
  for (const auto count : {std::size_t{1}, std::size_t{2}, std::size_t{5},
                           std::size_t{7}, std::size_t{9}, std::size_t{10}}) {
    const auto text = "#" + std::string(count, '1');
    requireClass(text, ColorClass::digitCount);
  }
}

TEST_CASE("the non-hex check comes before the digit count check",
          "[compiler-check][color]")
{
  requireClass("#GG", ColorClass::notHex);
  requireClass("#GGGGG", ColorClass::notHex);
}
