#include "cldrPluralSampleFiles.hxx"
#include "embedded-file.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/locale/plural.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::cardinalCategory;
using nacar::ordinalCategory;
using nacar::parsePluralOperands;
using nacar::PluralCategory;

constexpr std::string_view ELLIPSIS = "\xE2\x80\xA6";
constexpr std::string_view ASCII_ELLIPSIS = "...";
constexpr std::string_view SPACES = " \t\r\n";
constexpr std::string_view PLURAL_RULE_CLOSE = "</pluralRule>";
constexpr std::string_view PLURAL_RULES_CLOSE = "</pluralRules>";

struct Rule
{
  std::string category;
  std::vector<std::string> samples;
};

struct RuleSet
{
  std::vector<std::string> locales;
  std::vector<Rule> rules;
};

std::string embeddedFile(std::string_view name)
{
  const auto files = nacar::test::cldrPluralSampleFiles();
  const auto found =
      std::ranges::find(files, name, &nacar::test::EmbeddedFile::name);
  REQUIRE(found != files.end());
  return std::string{found->bytes.begin(), found->bytes.end()};
}

std::string withoutComments(std::string text)
{
  while (true) {
    const auto start = text.find("<!--");
    if (start == std::string::npos) {
      return text;
    }
    const auto end = text.find("-->", start);
    REQUIRE(end != std::string::npos);
    text.erase(start, end + 3 - start);
  }
}

std::string_view trim(std::string_view text)
{
  const auto first = text.find_first_not_of(SPACES);
  if (first == std::string_view::npos) {
    return {};
  }
  const auto last = text.find_last_not_of(SPACES);
  return text.substr(first, last - first + 1);
}

std::vector<std::string> splitWords(std::string_view text)
{
  auto words = std::vector<std::string>{};
  auto rest = trim(text);
  while (!rest.empty()) {
    const auto end = std::min(rest.find_first_of(SPACES), rest.size());
    words.emplace_back(rest.substr(0, end));
    rest = trim(rest.substr(end));
  }
  return words;
}

std::string_view attributeValue(std::string_view element, std::string_view name)
{
  const auto marker = std::string{name} + "=\"";
  const auto start = element.find(marker);
  REQUIRE(start != std::string_view::npos);
  const auto valueStart = start + marker.size();
  const auto end = element.find('"', valueStart);
  REQUIRE(end != std::string_view::npos);
  return element.substr(valueStart, end - valueStart);
}

std::size_t fractionDigits(std::string_view number)
{
  const auto dot = number.find('.');
  return dot == std::string_view::npos ? 0 : number.size() - dot - 1;
}

std::uint64_t digitsOf(std::string_view number)
{
  auto value = std::uint64_t{0};
  for (const auto digit : number) {
    if (digit != '.') {
      value = value * 10 + static_cast<std::uint64_t>(digit - '0');
    }
  }
  return value;
}

std::string decimalText(std::uint64_t value, std::size_t digits)
{
  auto text = std::to_string(value);
  while (text.size() < digits + 1) {
    text.insert(text.begin(), '0');
  }
  if (digits > 0) {
    text.insert(text.size() - digits, ".");
  }
  return text;
}

void expandToken(std::string_view token, std::vector<std::string>& values)
{
  const auto tilde = token.find('~');
  if (tilde == std::string_view::npos) {
    values.emplace_back(token);
    return;
  }
  const auto low = token.substr(0, tilde);
  const auto high = token.substr(tilde + 1);
  REQUIRE(low.find('c') == std::string_view::npos);
  REQUIRE(high.find('c') == std::string_view::npos);
  const auto digits = fractionDigits(low);
  REQUIRE(fractionDigits(high) == digits);
  const auto first = digitsOf(low);
  const auto last = digitsOf(high);
  REQUIRE(first <= last);
  for (auto value = first; value <= last; ++value) {
    values.push_back(decimalText(value, digits));
  }
}

std::vector<std::string> expandList(std::string_view list)
{
  auto values = std::vector<std::string>{};
  while (true) {
    const auto comma = list.find(',');
    const auto token = trim(list.substr(0, comma));
    if (!token.empty() && token != ELLIPSIS && token != ASCII_ELLIPSIS) {
      expandToken(token, values);
    }
    if (comma == std::string_view::npos) {
      return values;
    }
    list.remove_prefix(comma + 1);
  }
}

std::vector<std::string> expandSamples(std::string_view text)
{
  auto values = std::vector<std::string>{};
  const auto at = text.find('@');
  if (at == std::string_view::npos) {
    return values;
  }
  auto rest = text.substr(at);
  while (!rest.empty()) {
    REQUIRE(rest.front() == '@');
    const auto next = rest.find('@', 1);
    const auto section = rest.substr(0, next);
    const auto space = section.find(' ');
    const auto expanded =
        expandList(space == std::string_view::npos ? std::string_view{}
                                                   : section.substr(space));
    values.insert(values.end(), expanded.begin(), expanded.end());
    rest =
        next == std::string_view::npos ? std::string_view{} : rest.substr(next);
  }
  return values;
}

std::vector<RuleSet> parseSets(std::string_view xml, std::string_view type)
{
  const auto marker = "<plurals type=\"" + std::string{type} + "\">";
  const auto start = xml.find(marker);
  REQUIRE(start != std::string_view::npos);
  const auto end = xml.find("</plurals>", start);
  REQUIRE(end != std::string_view::npos);
  auto body = xml.substr(start + marker.size(), end - start - marker.size());

  auto sets = std::vector<RuleSet>{};
  while (body.find("<pluralRules ") != std::string_view::npos) {
    const auto open = body.find("<pluralRules ");
    const auto tagEnd = body.find('>', open);
    REQUIRE(tagEnd != std::string_view::npos);
    const auto close = body.find(PLURAL_RULES_CLOSE, tagEnd);
    REQUIRE(close != std::string_view::npos);
    auto set = RuleSet{};
    set.locales =
        splitWords(attributeValue(body.substr(open, tagEnd - open), "locales"));
    auto content = body.substr(tagEnd + 1, close - tagEnd - 1);
    while (content.find("<pluralRule ") != std::string_view::npos) {
      const auto ruleOpen = content.find("<pluralRule ");
      const auto ruleTagEnd = content.find('>', ruleOpen);
      REQUIRE(ruleTagEnd != std::string_view::npos);
      const auto ruleClose = content.find(PLURAL_RULE_CLOSE, ruleTagEnd);
      REQUIRE(ruleClose != std::string_view::npos);
      auto rule = Rule{};
      rule.category = std::string{
          attributeValue(content.substr(ruleOpen, ruleTagEnd - ruleOpen),
                         "count")};
      rule.samples = expandSamples(
          content.substr(ruleTagEnd + 1, ruleClose - ruleTagEnd - 1));
      set.rules.push_back(rule);
      content.remove_prefix(ruleClose + PLURAL_RULE_CLOSE.size());
    }
    sets.push_back(set);
    body.remove_prefix(close + PLURAL_RULES_CLOSE.size());
  }
  return sets;
}

PluralCategory categoryNamed(std::string_view name)
{
  if (name == "zero") {
    return PluralCategory::zero;
  }
  if (name == "one") {
    return PluralCategory::one;
  }
  if (name == "two") {
    return PluralCategory::two;
  }
  if (name == "few") {
    return PluralCategory::few;
  }
  if (name == "many") {
    return PluralCategory::many;
  }
  REQUIRE(name == "other");
  return PluralCategory::other;
}

std::size_t checkSets(const std::vector<RuleSet>& sets, bool ordinal)
{
  auto checked = std::size_t{0};
  for (const auto& set : sets) {
    for (const auto& locale : set.locales) {
      for (const auto& rule : set.rules) {
        const auto expected = categoryNamed(rule.category);
        if (expected != PluralCategory::other) {
          CHECK(!rule.samples.empty());
        }
        for (const auto& sample : rule.samples) {
          INFO("locale " << locale << ", category " << rule.category
                         << ", sample " << sample);
          const auto operands = parsePluralOperands(sample);
          REQUIRE(operands.has_value());
          const auto actual = ordinal ? ordinalCategory(locale, *operands)
                                      : cardinalCategory(locale, *operands);
          REQUIRE(actual.has_value());
          CHECK(*actual == expected);
          ++checked;
        }
      }
    }
  }
  return checked;
}
}

TEST_CASE("the embedded CLDR table holds exactly the two pinned plural files")
{
  const auto files = nacar::test::cldrPluralSampleFiles();
  CHECK(files.size() == 2);
  CHECK(std::ranges::find(files, std::string_view{"plurals.xml"},
                          &nacar::test::EmbeddedFile::name) != files.end());
  CHECK(std::ranges::find(files, std::string_view{"ordinals.xml"},
                          &nacar::test::EmbeddedFile::name) != files.end());
}

TEST_CASE("every CLDR cardinal sample maps to the category of its rule")
{
  const auto xml = withoutComments(embeddedFile("plurals.xml"));
  const auto sets = parseSets(xml, "cardinal");
  REQUIRE(sets.size() > 30);
  CHECK(checkSets(sets, false) > 1000);
}

TEST_CASE("every CLDR ordinal sample maps to the category of its rule")
{
  const auto xml = withoutComments(embeddedFile("ordinals.xml"));
  const auto sets = parseSets(xml, "ordinal");
  REQUIRE(sets.size() > 20);
  CHECK(checkSets(sets, true) > 300);
}

TEST_CASE("the sample expansion yields the ranges of the CLDR notation")
{
  const auto samples = expandSamples(
      "@integer 0~3, 100, 1c6, \xE2\x80\xA6 @decimal 1.0~1.2, 2.50, 0.00~0.01");
  const auto expected =
      std::vector<std::string>{"0",   "1",   "2",   "3",    "100",  "1c6",
                               "1.0", "1.1", "1.2", "2.50", "0.00", "0.01"};
  CHECK(samples == expected);
}
