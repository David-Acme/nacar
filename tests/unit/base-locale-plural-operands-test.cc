#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <string>
#include <string_view>
#include <type_traits>

namespace
{
using nacar::is;
using nacar::parsePluralOperands;
using nacar::PluralOperands;
using nacar::pluralOperands;
using nacar::locale_errors::INVALID_OPERAND;

template <typename T>
concept Pluralizable = requires(T value) { pluralOperands(value); };

static_assert(!Pluralizable<bool>);
static_assert(!Pluralizable<std::string>);
static_assert(Pluralizable<std::uint8_t>);
static_assert(std::is_same_v<decltype(pluralOperands(0)), PluralOperands>);
}

TEST_CASE("pluralOperands of zero has no visible fraction")
{
  const auto operands = pluralOperands(0);
  CHECK(operands.integer == "0");
  CHECK(operands.fraction.empty());
  CHECK(operands.exponent == 0);
}

TEST_CASE("pluralOperands of a negative integer uses its absolute value")
{
  CHECK(pluralOperands(-1).integer == "1");
  CHECK(pluralOperands(std::numeric_limits<std::int64_t>::min()).integer ==
        "9223372036854775808");
  CHECK(pluralOperands(std::numeric_limits<std::int8_t>::min()).integer ==
        "128");
}

TEST_CASE("pluralOperands keeps every unsigned 64-bit value")
{
  CHECK(pluralOperands(std::numeric_limits<std::uint64_t>::max()).integer ==
        "18446744073709551615");
  CHECK(pluralOperands(std::uint16_t{65535}).integer == "65535");
}

TEST_CASE("parsePluralOperands keeps the visible fraction digits")
{
  const auto plain = parsePluralOperands("1");
  const auto zeroFraction = parsePluralOperands("1.0");
  REQUIRE(plain.has_value());
  REQUIRE(zeroFraction.has_value());
  CHECK(plain->integer == "1");
  CHECK(plain->fraction.empty());
  CHECK(zeroFraction->integer == "1");
  CHECK(zeroFraction->fraction == "0");
  CHECK(parsePluralOperands("1.50")->fraction == "50");
}

TEST_CASE("parsePluralOperands ignores the sign")
{
  CHECK(parsePluralOperands("-1.50")->integer == "1");
  CHECK(parsePluralOperands("-1.50")->fraction == "50");
  CHECK(parsePluralOperands("+7")->integer == "7");
  CHECK(parsePluralOperands("-0")->integer == "0");
}

TEST_CASE("parsePluralOperands drops leading zeros of the integer part")
{
  const auto operands = parsePluralOperands("007.10");
  REQUIRE(operands.has_value());
  CHECK(operands->integer == "7");
  CHECK(operands->fraction == "10");
  CHECK(parsePluralOperands("0.5")->integer == "0");
}

TEST_CASE("parsePluralOperands accepts integers beyond 64 bits")
{
  CHECK(parsePluralOperands("123456789012345678901234567890")->integer ==
        "123456789012345678901234567890");
}

TEST_CASE("parsePluralOperands shifts the decimal point of a compact exponent")
{
  const auto million = parsePluralOperands("1c6");
  REQUIRE(million.has_value());
  CHECK(million->integer == "1000000");
  CHECK(million->fraction.empty());
  CHECK(million->exponent == 6);

  const auto fraction = parsePluralOperands("1.2005c3");
  REQUIRE(fraction.has_value());
  CHECK(fraction->integer == "1200");
  CHECK(fraction->fraction == "5");
  CHECK(fraction->exponent == 3);

  const auto seven = parsePluralOperands("1.0000001c6");
  REQUIRE(seven.has_value());
  CHECK(seven->integer == "1000000");
  CHECK(seven->fraction == "1");

  CHECK(parsePluralOperands("1.50c1")->integer == "15");
  CHECK(parsePluralOperands("1.50c1")->fraction == "0");
  CHECK(parsePluralOperands("0.5c1")->integer == "5");
  CHECK(parsePluralOperands("0.5c1")->fraction.empty());
  CHECK(parsePluralOperands("1.5c3")->integer == "1500");
}

TEST_CASE("parsePluralOperands accepts e as the exponent marker")
{
  const auto operands = parsePluralOperands("1e2");
  REQUIRE(operands.has_value());
  CHECK(operands->integer == "100");
  CHECK(operands->exponent == 2);
}

TEST_CASE(
    "parsePluralOperands accepts an exponent of zero and the maximum of 18")
{
  CHECK(parsePluralOperands("1c0")->exponent == 0);
  const auto maximum = parsePluralOperands("2c18");
  REQUIRE(maximum.has_value());
  CHECK(maximum->integer == "2" + std::string(18, '0'));
  CHECK(maximum->exponent == 18);
}

TEST_CASE("parsePluralOperands rejects an exponent above 18")
{
  const auto result = parsePluralOperands("1c19");
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_OPERAND));
  CHECK(!parsePluralOperands("1c1000000000000000000000").has_value());
}

TEST_CASE("parsePluralOperands rejects an empty or signed-only text")
{
  for (const auto text :
       {std::string_view{""}, std::string_view{"-"}, std::string_view{"+"}}) {
    const auto result = parsePluralOperands(text);
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), INVALID_OPERAND));
  }
}

TEST_CASE("parsePluralOperands rejects a fraction without digits")
{
  for (const auto text : {std::string_view{".5"}, std::string_view{"1."},
                          std::string_view{"1.c2"}}) {
    const auto result = parsePluralOperands(text);
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), INVALID_OPERAND));
  }
}

TEST_CASE("parsePluralOperands rejects an exponent without digits")
{
  for (const auto text : {std::string_view{"1c"}, std::string_view{"1e"},
                          std::string_view{"1c-2"}}) {
    const auto result = parsePluralOperands(text);
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), INVALID_OPERAND));
  }
}

TEST_CASE("parsePluralOperands rejects text that is not a decimal number")
{
  for (const auto text :
       {std::string_view{"1..2"}, std::string_view{"1.2.3"},
        std::string_view{"abc"}, std::string_view{"1 "}, std::string_view{" 1"},
        std::string_view{"1,5"}, std::string_view{"1c6c7"},
        std::string_view{"0x10"}, std::string_view{"1.5e"}}) {
    const auto result = parsePluralOperands(text);
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), INVALID_OPERAND));
    CHECK(result.error().detail == text);
  }
}
