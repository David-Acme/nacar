#include "base/locale/plural-table.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <span>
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
using nacar::locale_errors::INVALID_TABLE;

using Bytes = std::vector<std::uint8_t>;

struct RelationSpec
{
  std::uint8_t operand;
  bool negated;
  std::uint32_t modulus;
  std::uint32_t low;
  std::uint32_t high;
};

Bytes le(std::uint32_t value, std::size_t width)
{
  auto bytes = Bytes{};
  for (auto index = std::size_t{0}; index < width; ++index) {
    bytes.push_back(static_cast<std::uint8_t>(value >> (8 * index)));
  }
  return bytes;
}

Bytes join(std::initializer_list<Bytes> parts)
{
  auto joined = Bytes{};
  for (const auto& part : parts) {
    joined.insert(joined.end(), part.begin(), part.end());
  }
  return joined;
}

Bytes relation(const RelationSpec& spec)
{
  return join({Bytes{spec.operand},
               Bytes{static_cast<std::uint8_t>(spec.negated ? 1 : 0)},
               le(spec.modulus, 4), le(1, 2), le(spec.low, 4),
               le(spec.high, 4)});
}

Bytes group(std::initializer_list<Bytes> relations)
{
  auto joined = Bytes{static_cast<std::uint8_t>(relations.size())};
  for (const auto& part : relations) {
    joined.insert(joined.end(), part.begin(), part.end());
  }
  return joined;
}

Bytes rule(std::uint8_t category, std::initializer_list<Bytes> groups)
{
  auto joined = Bytes{category, static_cast<std::uint8_t>(groups.size())};
  for (const auto& part : groups) {
    joined.insert(joined.end(), part.begin(), part.end());
  }
  return joined;
}

Bytes ruleSet(std::initializer_list<Bytes> rules)
{
  auto joined = Bytes{static_cast<std::uint8_t>(rules.size())};
  for (const auto& part : rules) {
    joined.insert(joined.end(), part.begin(), part.end());
  }
  return joined;
}

Bytes tableWithKey(std::string_view key, const Bytes& set)
{
  auto name = Bytes{};
  for (auto index = std::size_t{0}; index < 12; ++index) {
    name.push_back(index < key.size() ? static_cast<std::uint8_t>(key[index])
                                      : 0);
  }
  const auto setOffset = std::uint32_t{32};
  return join({Bytes{'N', 'P', 'L', 'R'}, le(1, 4), le(1, 4), name,
               le(setOffset, 4), le(setOffset, 4), set});
}

constexpr auto OPERAND_I = std::uint8_t{1};

Bytes englishOneForIOne()
{
  return tableWithKey("en",
                      ruleSet({rule(1, {group({relation({.operand = OPERAND_I,
                                                         .negated = false,
                                                         .modulus = 0,
                                                         .low = 1,
                                                         .high = 1})})})}));
}

struct SelectSpec
{
  const Bytes& table;
  std::string_view locale;
  std::string_view number;
};

nacar::Result<PluralCategory> select(SelectSpec spec)
{
  const auto operands = parsePluralOperands(spec.number);
  REQUIRE(operands.has_value());
  return selectPluralCategory(std::span<const std::uint8_t>{spec.table},
                              PluralQuery{.kind = PluralKind::cardinal,
                                          .canonicalLocale = spec.locale,
                                          .operands = *operands});
}

struct SelectedSpec
{
  const Bytes& table;
  std::string_view locale;
  std::string_view number;
};

PluralCategory selected(SelectedSpec spec)
{
  const auto category = select(SelectSpec{.table = spec.table,
                                          .locale = spec.locale,
                                          .number = spec.number});
  REQUIRE(category.has_value());
  return *category;
}
}

TEST_CASE(
    "a table selects the category of the first rule whose condition holds")
{
  const auto table =
      tableWithKey("en",
                   ruleSet({rule(1, {group({relation({.operand = OPERAND_I,
                                                      .negated = false,
                                                      .modulus = 0,
                                                      .low = 1,
                                                      .high = 1})})}),
                            rule(3, {group({relation({.operand = OPERAND_I,
                                                      .negated = false,
                                                      .modulus = 0,
                                                      .low = 1,
                                                      .high = 1})})})}));
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "1"}) ==
        PluralCategory::one);
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "2"}) ==
        PluralCategory::other);
}

TEST_CASE("a negated relation holds for every value outside its range")
{
  const auto table =
      tableWithKey("en",
                   ruleSet({rule(1, {group({relation({.operand = OPERAND_I,
                                                      .negated = true,
                                                      .modulus = 0,
                                                      .low = 1,
                                                      .high = 1})})})}));
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "1"}) ==
        PluralCategory::other);
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "2"}) ==
        PluralCategory::one);
  CHECK(
      selected(SelectedSpec{.table = table, .locale = "en", .number = "1.5"}) ==
      PluralCategory::other);
}

TEST_CASE("a modulus relation reads the decimal remainder")
{
  const auto table =
      tableWithKey("en", ruleSet({rule(1, {group({relation({.operand = 0,
                                                            .negated = false,
                                                            .modulus = 10,
                                                            .low = 1,
                                                            .high = 1})})})}));
  CHECK(
      selected(SelectedSpec{.table = table, .locale = "en", .number = "21"}) ==
      PluralCategory::one);
  CHECK(
      selected(SelectedSpec{.table = table, .locale = "en", .number = "11"}) ==
      PluralCategory::one);
  CHECK(selected(
            SelectedSpec{.table = table, .locale = "en", .number = "11.5"}) ==
        PluralCategory::other);
  CHECK(
      selected(SelectedSpec{.table = table, .locale = "en", .number = "1.5"}) ==
      PluralCategory::other);
}

TEST_CASE("each operand is read from the parsed number")
{
  const auto visibleDigits =
      tableWithKey("en", ruleSet({rule(1, {group({relation({.operand = 4,
                                                            .negated = false,
                                                            .modulus = 0,
                                                            .low = 2,
                                                            .high = 2})})})}));
  CHECK(selected(SelectedSpec{.table = visibleDigits,
                              .locale = "en",
                              .number = "1.50"}) == PluralCategory::one);
  CHECK(selected(SelectedSpec{.table = visibleDigits,
                              .locale = "en",
                              .number = "1.5"}) == PluralCategory::other);

  const auto withoutTrailing =
      tableWithKey("en", ruleSet({rule(1, {group({relation({.operand = 5,
                                                            .negated = false,
                                                            .modulus = 0,
                                                            .low = 1,
                                                            .high = 1})})})}));
  CHECK(selected(SelectedSpec{.table = withoutTrailing,
                              .locale = "en",
                              .number = "1.50"}) == PluralCategory::one);
  CHECK(selected(SelectedSpec{.table = withoutTrailing,
                              .locale = "en",
                              .number = "1.0"}) == PluralCategory::other);

  const auto trimmed =
      tableWithKey("en", ruleSet({rule(1, {group({relation({.operand = 3,
                                                            .negated = false,
                                                            .modulus = 0,
                                                            .low = 5,
                                                            .high = 5})})})}));
  CHECK(selected(
            SelectedSpec{.table = trimmed, .locale = "en", .number = "1.50"}) ==
        PluralCategory::one);

  const auto fraction =
      tableWithKey("en", ruleSet({rule(1, {group({relation({.operand = 2,
                                                            .negated = false,
                                                            .modulus = 0,
                                                            .low = 50,
                                                            .high = 50})})})}));
  CHECK(selected(SelectedSpec{.table = fraction,
                              .locale = "en",
                              .number = "1.50"}) == PluralCategory::one);

  const auto exponent =
      tableWithKey("en", ruleSet({rule(1, {group({relation({.operand = 6,
                                                            .negated = false,
                                                            .modulus = 0,
                                                            .low = 6,
                                                            .high = 6})})})}));
  CHECK(selected(
            SelectedSpec{.table = exponent, .locale = "en", .number = "1c6"}) ==
        PluralCategory::one);
  CHECK(selected(
            SelectedSpec{.table = exponent, .locale = "en", .number = "1"}) ==
        PluralCategory::other);
}

TEST_CASE("a group that fails lets the next group of the rule hold")
{
  const auto table =
      tableWithKey("en",
                   ruleSet({rule(1, {group({relation({.operand = OPERAND_I,
                                                      .negated = false,
                                                      .modulus = 0,
                                                      .low = 5,
                                                      .high = 5})}),
                                     group({relation({.operand = OPERAND_I,
                                                      .negated = false,
                                                      .modulus = 0,
                                                      .low = 1,
                                                      .high = 1})})})}));
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "1"}) ==
        PluralCategory::one);
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "2"}) ==
        PluralCategory::other);
}

TEST_CASE("a rule set with no rules selects other")
{
  CHECK(selected(SelectedSpec{.table = tableWithKey("en", ruleSet({})),
                              .locale = "en",
                              .number = "1"}) == PluralCategory::other);
}

TEST_CASE("a table falls back from a locale to its language and then to other")
{
  const auto table = englishOneForIOne();
  CHECK(selected(SelectedSpec{.table = table, .locale = "en", .number = "1"}) ==
        PluralCategory::one);
  CHECK(selected(
            SelectedSpec{.table = table, .locale = "en-US", .number = "1"}) ==
        PluralCategory::one);
  CHECK(selected(SelectedSpec{.table = table,
                              .locale = "en-Latn-US",
                              .number = "1"}) == PluralCategory::one);
  CHECK(selected(SelectedSpec{.table = table, .locale = "fr", .number = "1"}) ==
        PluralCategory::other);
  CHECK(selected(SelectedSpec{.table = table, .locale = "e", .number = "1"}) ==
        PluralCategory::other);
}

TEST_CASE("a table with the wrong magic is rejected")
{
  auto table = englishOneForIOne();
  table[0] = 'X';
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "1"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}

TEST_CASE("a table shorter than its header is rejected")
{
  auto table = englishOneForIOne();
  table.resize(11);
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "1"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}

TEST_CASE("a table with another format version is rejected")
{
  auto table = englishOneForIOne();
  table[4] = 2;
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "1"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}

TEST_CASE("a table whose entries run past its end is rejected")
{
  auto table = englishOneForIOne();
  table[8] = 200;
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "1"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}

TEST_CASE("a rule set offset past the end of the table is rejected")
{
  auto table = englishOneForIOne();
  table[24] = 0xF0;
  table[25] = 0xFF;
  table[26] = 0xFF;
  table[27] = 0xFF;
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "1"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}

TEST_CASE("a rule set with an unknown category or operand is rejected")
{
  auto category = englishOneForIOne();
  category[33] = 6;
  auto operand = englishOneForIOne();
  operand[36] = 7;
  auto negated = englishOneForIOne();
  negated[37] = 2;
  for (const auto* table : {&category, &operand, &negated}) {
    const auto result =
        select(SelectSpec{.table = *table, .locale = "en", .number = "1"});
    REQUIRE(!result.has_value());
    CHECK(is(result.error(), INVALID_TABLE));
  }
}

TEST_CASE("a rule set cut short is rejected")
{
  auto table = englishOneForIOne();
  table.pop_back();
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "1"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}

TEST_CASE("a rule set that claims more rules than it holds is rejected")
{
  auto table = englishOneForIOne();
  table[32] = 2;
  const auto result =
      select(SelectSpec{.table = table, .locale = "en", .number = "2"});
  REQUIRE(!result.has_value());
  CHECK(is(result.error(), INVALID_TABLE));
}
