#include "base/locale/plural-table.hxx"
#include "cldrPluralToolFiles.hxx"
#include "embedded-file.hxx"
#include "plurals/plural-pack-errors.hxx"
#include "plurals/plurals.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/plural.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::is;
using nacar::parsePluralOperands;
using nacar::PluralCategory;
using nacar::locale_detail::PluralKind;
using nacar::locale_detail::PluralQuery;
using nacar::locale_detail::selectPluralCategory;
using nacar::plural_pack::packPlurals;
using nacar::plural_pack_errors::DUPLICATE_LOCALE;
using nacar::plural_pack_errors::INVALID_CATEGORY;
using nacar::plural_pack_errors::INVALID_RULE;
using nacar::plural_pack_errors::KEY_TOO_LONG;
using nacar::plural_pack_errors::MALFORMED_XML;
using nacar::plural_pack_errors::MISSING_PLURALS;

constexpr std::string_view EMPTY_ORDINALS =
    "<supplementalData><plurals type=\"ordinal\"></plurals></supplementalData>";

std::string cardinalXml(std::string_view rules)
{
  return "<supplementalData><plurals type=\"cardinal\">" + std::string{rules} +
         "</plurals></supplementalData>";
}

std::string xmlFor(std::string_view locales, std::string_view rules)
{
  return cardinalXml("<pluralRules locales=\"" + std::string{locales} + "\">" +
                     std::string{rules} + "</pluralRules>");
}

nacar::Result<std::vector<std::uint8_t>> packCardinal(std::string_view xml)
{
  return packPlurals(xml, EMPTY_ORDINALS);
}

struct SelectCardinalSpec
{
  const std::vector<std::uint8_t>& table;
  std::string_view locale;
  std::string_view number;
};

PluralCategory selectCardinal(SelectCardinalSpec spec)
{
  const auto operands = parsePluralOperands(spec.number);
  REQUIRE(operands.has_value());
  const auto category =
      selectPluralCategory(std::span<const std::uint8_t>{spec.table},
                           PluralQuery{.kind = PluralKind::cardinal,
                                       .canonicalLocale = spec.locale,
                                       .operands = *operands});
  REQUIRE(category.has_value());
  return *category;
}

std::string embeddedFile(std::string_view name)
{
  const auto files = nacar::test::cldrPluralToolFiles();
  const auto found =
      std::ranges::find(files, name, &nacar::test::EmbeddedFile::name);
  REQUIRE(found != files.end());
  return std::string{found->bytes.begin(), found->bytes.end()};
}
}

TEST_CASE("the embedded CLDR table holds exactly the two pinned plural files")
{
  const auto files = nacar::test::cldrPluralToolFiles();
  CHECK(files.size() == 2);
  CHECK(std::ranges::find(files, std::string_view{"plurals.xml"},
                          &nacar::test::EmbeddedFile::name) != files.end());
  CHECK(std::ranges::find(files, std::string_view{"ordinals.xml"},
                          &nacar::test::EmbeddedFile::name) != files.end());
}

TEST_CASE("a packed table answers the rules of its XML")
{
  const auto packed = packCardinal(
      xmlFor("xx",
             "<pluralRule count=\"one\">i = 1 and v = 0 @integer 1</pluralRule>"
             "<pluralRule count=\"few\">n % 10 = 2..4 and n % 100 != 12..14 "
             "@integer 2</pluralRule>"
             "<pluralRule count=\"other\"> @integer 0</pluralRule>"));
  REQUIRE(packed.has_value());
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "1"}) ==
        PluralCategory::one);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "1.0"}) ==
        PluralCategory::other);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "1.5"}) ==
        PluralCategory::other);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "22"}) ==
        PluralCategory::few);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "12"}) ==
        PluralCategory::other);
}

TEST_CASE("a packed table evaluates the w, t and exponent operands")
{
  const auto packed = packCardinal(
      xmlFor("xx",
             "<pluralRule count=\"one\">w = 1 and t = 5 @integer 1</pluralRule>"
             "<pluralRule count=\"two\">e = 6 @integer 1c6</pluralRule>"
             "<pluralRule count=\"other\"> @integer 0</pluralRule>"));
  REQUIRE(packed.has_value());
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "1.50"}) ==
        PluralCategory::one);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "1.05"}) ==
        PluralCategory::other);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "xx",
                                          .number = "1c6"}) ==
        PluralCategory::two);
}

TEST_CASE("a packed table lists a locale under its canonical identifier")
{
  const auto packed = packCardinal(
      xmlFor("sr_Latn kok_latn",
             "<pluralRule count=\"one\">n = 1 @integer 1</pluralRule>"
             "<pluralRule count=\"other\"> @integer 0</pluralRule>"));
  REQUIRE(packed.has_value());
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "sr-Latn",
                                          .number = "1"}) ==
        PluralCategory::one);
  CHECK(selectCardinal(SelectCardinalSpec{.table = *packed,
                                          .locale = "kok-Latn",
                                          .number = "1"}) ==
        PluralCategory::one);
}

TEST_CASE(
    "packing rejects a rule that uses a keyword outside the supported syntax")
{
  for (const auto rule : {"n in 1..2", "n mod 10 = 1", "n is 1",
                          "n within 1..2", "n = 1 xor n = 2", "n = 1 or"}) {
    const auto packed = packCardinal(
        xmlFor("xx", "<pluralRule count=\"one\">" + std::string{rule} +
                         " @integer 1</pluralRule>"));
    REQUIRE(!packed.has_value());
    CHECK(is(packed.error(), INVALID_RULE));
  }
}

TEST_CASE("packing rejects a zero modulus and a reversed range")
{
  const auto zero = packCardinal(
      xmlFor("xx",
             "<pluralRule count=\"one\">n % 0 = 1 @integer 1</pluralRule>"));
  REQUIRE(!zero.has_value());
  CHECK(is(zero.error(), INVALID_RULE));
  const auto reversed = packCardinal(
      xmlFor("xx",
             "<pluralRule count=\"one\">n = 5..2 @integer 1</pluralRule>"));
  REQUIRE(!reversed.has_value());
  CHECK(is(reversed.error(), INVALID_RULE));
}

TEST_CASE("packing rejects an unknown category and a category given twice")
{
  const auto unknown = packCardinal(
      xmlFor("xx",
             "<pluralRule count=\"eleven\">n = 1 @integer 1</pluralRule>"));
  REQUIRE(!unknown.has_value());
  CHECK(is(unknown.error(), INVALID_CATEGORY));
  const auto twice = packCardinal(
      xmlFor("xx", "<pluralRule count=\"one\">n = 1 @integer 1</pluralRule>"
                   "<pluralRule count=\"one\">n = 2 @integer 2</pluralRule>"));
  REQUIRE(!twice.has_value());
  CHECK(is(twice.error(), INVALID_CATEGORY));
}

TEST_CASE(
    "packing rejects a condition on other and a missing condition elsewhere")
{
  const auto otherCondition = packCardinal(
      xmlFor("xx",
             "<pluralRule count=\"other\">n = 1 @integer 2</pluralRule>"));
  REQUIRE(!otherCondition.has_value());
  CHECK(is(otherCondition.error(), INVALID_RULE));
  const auto missingCondition = packCardinal(
      xmlFor("xx", "<pluralRule count=\"one\"> @integer 1</pluralRule>"));
  REQUIRE(!missingCondition.has_value());
  CHECK(is(missingCondition.error(), INVALID_RULE));
}

TEST_CASE("packing rejects a locale that appears twice in one type")
{
  const auto twice = packCardinal(
      cardinalXml("<pluralRules locales=\"xx\"><pluralRule count=\"other\"> "
                  "@integer 0</pluralRule></pluralRules>"
                  "<pluralRules locales=\"yy xx\"><pluralRule count=\"other\"> "
                  "@integer 0</pluralRule></pluralRules>"));
  REQUIRE(!twice.has_value());
  CHECK(is(twice.error(), DUPLICATE_LOCALE));
}

TEST_CASE("packing rejects a locale identifier longer than the table key")
{
  const auto packed = packCardinal(
      xmlFor("abcdefgh-Latn-US",
             "<pluralRule count=\"other\"> @integer 0</pluralRule>"));
  REQUIRE(!packed.has_value());
  CHECK(is(packed.error(), KEY_TOO_LONG));
}

TEST_CASE("packing rejects an element that is not closed")
{
  const auto packed =
      packCardinal(xmlFor("xx", "<pluralRule count=\"other\"> @integer 0"));
  REQUIRE(!packed.has_value());
  CHECK(is(packed.error(), MALFORMED_XML));
}

TEST_CASE("packing rejects XML with no plurals element of the requested type")
{
  const auto packed = packPlurals(EMPTY_ORDINALS, EMPTY_ORDINALS);
  REQUIRE(!packed.has_value());
  CHECK(is(packed.error(), MISSING_PLURALS));
}

TEST_CASE("the committed table is the packed pinned CLDR XML")
{
  const auto packed =
      packPlurals(embeddedFile("plurals.xml"), embeddedFile("ordinals.xml"));
  REQUIRE(packed.has_value());
  const auto bundled = nacar::locale_detail::bundledPlurals();
  CHECK(std::vector<std::uint8_t>(bundled.begin(), bundled.end()) == *packed);
}
