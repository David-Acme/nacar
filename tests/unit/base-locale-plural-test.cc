#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::cardinalCategory;
using nacar::is;
using nacar::ordinalCategory;
using nacar::parsePluralOperands;
using nacar::PluralCategory;
using nacar::PluralOperands;
using nacar::pluralOperands;
using nacar::locale_errors::INVALID_IDENTIFIER;
using nacar::locale_errors::INVALID_OPERAND;

void rejectedAsInvalidOperand(const PluralOperands& operands)
{
  const auto cardinal = cardinalCategory("en", operands);
  REQUIRE(!cardinal.has_value());
  CHECK(is(cardinal.error(), INVALID_OPERAND));
  const auto ordinal = ordinalCategory("en", operands);
  REQUIRE(!ordinal.has_value());
  CHECK(is(ordinal.error(), INVALID_OPERAND));
}

PluralCategory cardinal(std::string_view locale, std::string_view number)
{
  const auto operands = parsePluralOperands(number);
  REQUIRE(operands.has_value());
  const auto category = cardinalCategory(locale, *operands);
  REQUIRE(category.has_value());
  return *category;
}

PluralCategory ordinal(std::string_view locale, std::string_view number)
{
  const auto operands = parsePluralOperands(number);
  REQUIRE(operands.has_value());
  const auto category = ordinalCategory(locale, *operands);
  REQUIRE(category.has_value());
  return *category;
}
}

TEST_CASE(
    "English cardinal uses one only for an integer 1 without visible fraction")
{
  CHECK(cardinal("en", "1") == PluralCategory::one);
  CHECK(cardinal("en", "-1") == PluralCategory::one);
  CHECK(cardinal("en", "1.0") == PluralCategory::other);
  CHECK(cardinal("en", "1.5") == PluralCategory::other);
  CHECK(cardinal("en", "0") == PluralCategory::other);
  CHECK(cardinal("en", "2") == PluralCategory::other);
  CHECK(cardinal("en", "-0") == PluralCategory::other);
}

TEST_CASE("cardinal of an integer from pluralOperands matches its text")
{
  const auto operands = pluralOperands(1000000);
  const auto category = cardinalCategory("fr", operands);
  REQUIRE(category.has_value());
  CHECK(*category == PluralCategory::many);
}

TEST_CASE("French cardinal treats a compact exponent as the full value")
{
  CHECK(cardinal("fr", "0") == PluralCategory::one);
  CHECK(cardinal("fr", "1.5") == PluralCategory::one);
  CHECK(cardinal("fr", "2") == PluralCategory::other);
  CHECK(cardinal("fr", "1000000") == PluralCategory::many);
  CHECK(cardinal("fr", "1c6") == PluralCategory::many);
  CHECK(cardinal("fr", "1e6") == PluralCategory::many);
  CHECK(cardinal("fr", "1.0000001c6") == PluralCategory::many);
  CHECK(cardinal("fr", "1c3") == PluralCategory::other);
  CHECK(cardinal("fr", "1.5c3") == PluralCategory::other);
  CHECK(cardinal("fr", "1000001") == PluralCategory::other);
}

TEST_CASE("cardinal rules use the last digits of a very large integer")
{
  CHECK(cardinal("ru", "1000000000000000000000001") == PluralCategory::one);
  CHECK(cardinal("ru", "1000000000000000000000011") == PluralCategory::many);
  CHECK(cardinal("fr", "1000000000000000000000000") == PluralCategory::many);
  CHECK(cardinal("ru", "123456789012345678901234567892") ==
        PluralCategory::few);
  CHECK(cardinal("ru", "123456789012345678901234567890") ==
        PluralCategory::many);
}

TEST_CASE("Russian cardinal separates one, few, many and other")
{
  CHECK(cardinal("ru", "1") == PluralCategory::one);
  CHECK(cardinal("ru", "21") == PluralCategory::one);
  CHECK(cardinal("ru", "2") == PluralCategory::few);
  CHECK(cardinal("ru", "22") == PluralCategory::few);
  CHECK(cardinal("ru", "5") == PluralCategory::many);
  CHECK(cardinal("ru", "0") == PluralCategory::many);
  CHECK(cardinal("ru", "11") == PluralCategory::many);
  CHECK(cardinal("ru", "111") == PluralCategory::many);
  CHECK(cardinal("ru", "1.5") == PluralCategory::other);
}

TEST_CASE("Welsh and Irish cardinal use zero, two, few and many")
{
  CHECK(cardinal("cy", "0") == PluralCategory::zero);
  CHECK(cardinal("cy", "2") == PluralCategory::two);
  CHECK(cardinal("cy", "3") == PluralCategory::few);
  CHECK(cardinal("cy", "6") == PluralCategory::many);
  CHECK(cardinal("cy", "4") == PluralCategory::other);
  CHECK(cardinal("ga", "6") == PluralCategory::few);
  CHECK(cardinal("ga", "7") == PluralCategory::many);
  CHECK(cardinal("ga", "11") == PluralCategory::other);
}

TEST_CASE("Lithuanian cardinal reads the visible fraction digits")
{
  CHECK(cardinal("lt", "11") == PluralCategory::other);
  CHECK(cardinal("lt", "21") == PluralCategory::one);
  CHECK(cardinal("lt", "2") == PluralCategory::few);
  CHECK(cardinal("lt", "1.5") == PluralCategory::many);
  CHECK(cardinal("lt", "1.0") == PluralCategory::one);
  CHECK(cardinal("lt", "0") == PluralCategory::other);
}

TEST_CASE("cardinal of an unknown language is other")
{
  CHECK(cardinal("xx", "1") == PluralCategory::other);
  CHECK(cardinal("und", "1") == PluralCategory::other);
  CHECK(cardinal("root", "1") == PluralCategory::other);
}

TEST_CASE("cardinal falls back from a script and region to the language")
{
  CHECK(cardinal("sr-Latn-RS", "2") == PluralCategory::few);
  CHECK(cardinal("sr-Latn", "2") == PluralCategory::few);
  CHECK(cardinal("sr-RS", "2") == PluralCategory::few);
  CHECK(cardinal("pt-BR", "1") == PluralCategory::one);
  CHECK(cardinal("pt-BR", "1.5") == PluralCategory::one);
}

TEST_CASE("cardinal prefers an exact locale over its language")
{
  CHECK(cardinal("pt-PT", "1.5") == PluralCategory::other);
  CHECK(cardinal("pt", "1.5") == PluralCategory::one);
  CHECK(cardinal("pt_PT", "1") == PluralCategory::one);
}

TEST_CASE("cardinal accepts an underscore and any letter case in a locale")
{
  CHECK(cardinal("en_US", "1") == PluralCategory::one);
  CHECK(cardinal("EN-us", "1") == PluralCategory::one);
  CHECK(cardinal("sr_latn_rs", "2") == PluralCategory::few);
  CHECK(cardinal("kok_latn", "1") == PluralCategory::one);
}

TEST_CASE("cardinal rejects a malformed locale identifier")
{
  for (const auto locale :
       {"", "e", "en-", "-en", "en--US", "en_", "1en", "123", "en-1",
        "en-Latnn", "en-US-x", "en-US-u-ca-gregory", "abcdefghi",
        "en-Latn-US-x"}) {
    const auto operands = parsePluralOperands("1");
    REQUIRE(operands.has_value());
    const auto category = cardinalCategory(locale, *operands);
    REQUIRE(!category.has_value());
    CHECK(is(category.error(), INVALID_IDENTIFIER));
    CHECK(category.error().detail == locale);
  }
}

TEST_CASE("English ordinal names 1st, 2nd, 3rd and 4th")
{
  CHECK(ordinal("en", "1") == PluralCategory::one);
  CHECK(ordinal("en", "2") == PluralCategory::two);
  CHECK(ordinal("en", "3") == PluralCategory::few);
  CHECK(ordinal("en", "4") == PluralCategory::other);
  CHECK(ordinal("en", "11") == PluralCategory::other);
  CHECK(ordinal("en", "12") == PluralCategory::other);
  CHECK(ordinal("en", "13") == PluralCategory::other);
  CHECK(ordinal("en", "21") == PluralCategory::one);
  CHECK(ordinal("en", "22") == PluralCategory::two);
  CHECK(ordinal("en", "23") == PluralCategory::few);
  CHECK(ordinal("en", "111") == PluralCategory::other);
  CHECK(ordinal("en", "1.5") == PluralCategory::other);
}

TEST_CASE("ordinal uses the ordinal rules and not the cardinal rules")
{
  CHECK(ordinal("it", "11") == PluralCategory::many);
  CHECK(cardinal("it", "11") == PluralCategory::other);
  CHECK(ordinal("ru", "1") == PluralCategory::other);
  CHECK(ordinal("xx", "1") == PluralCategory::other);
}

TEST_CASE("ordinal rejects a malformed locale identifier")
{
  const auto operands = parsePluralOperands("1");
  REQUIRE(operands.has_value());
  const auto category = ordinalCategory("en-", *operands);
  REQUIRE(!category.has_value());
  CHECK(is(category.error(), INVALID_IDENTIFIER));
}

TEST_CASE("cardinal and ordinal reject an operand with an empty integer")
{
  rejectedAsInvalidOperand(PluralOperands{.integer = "", .fraction = {}});
  rejectedAsInvalidOperand(PluralOperands{.integer = "", .fraction = "5"});
}

TEST_CASE("cardinal and ordinal reject an integer that is not digits")
{
  for (const auto integer : {std::string_view{"1,5"}, std::string_view{"-1"},
                             std::string_view{"+1"}, std::string_view{"1.5"},
                             std::string_view{"1 "}, std::string_view{"x"}}) {
    rejectedAsInvalidOperand(
        PluralOperands{.integer = std::string{integer}, .fraction = {}});
  }
}

TEST_CASE("cardinal and ordinal reject a fraction that is not digits")
{
  for (const auto fraction : {std::string_view{"x"}, std::string_view{"-5"},
                              std::string_view{"5."}, std::string_view{"5 "}}) {
    rejectedAsInvalidOperand(
        PluralOperands{.integer = "1", .fraction = std::string{fraction}});
  }
}

TEST_CASE("cardinal and ordinal reject an exponent above 18")
{
  rejectedAsInvalidOperand(
      PluralOperands{.integer = "1", .fraction = {}, .exponent = 19});
  rejectedAsInvalidOperand(
      PluralOperands{.integer = "1", .fraction = {}, .exponent = 40});
  rejectedAsInvalidOperand(
      PluralOperands{.integer = "1", .fraction = {}, .exponent = 4000000000u});
}

TEST_CASE("cardinal and ordinal accept an exponent of 18 and an integer with "
          "leading zeros")
{
  const auto many = cardinalCategory("fr", PluralOperands{.integer = "1000000",
                                                          .fraction = {},
                                                          .exponent = 18});
  REQUIRE(many.has_value());
  CHECK(*many == PluralCategory::many);
  const auto one =
      cardinalCategory("en", PluralOperands{.integer = "0001", .fraction = {}});
  REQUIRE(one.has_value());
  CHECK(*one == PluralCategory::one);
  const auto two =
      ordinalCategory("en", PluralOperands{.integer = "0002", .fraction = {}});
  REQUIRE(two.has_value());
  CHECK(*two == PluralCategory::two);
}
