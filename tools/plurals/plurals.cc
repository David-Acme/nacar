#include "plurals/plurals.hxx"

#include "base/locale/locale-tag.hxx"
#include "base/locale/plural-format.hxx"
#include "plurals/plural-pack-errors.hxx"
#include "plurals/plural-rules.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::plural_pack
{
namespace
{
using Bytes = std::vector<std::uint8_t>;
using RuleSets = std::map<std::string, Bytes>;

constexpr std::array<std::string_view, plural_format::CATEGORY_COUNT>
    CATEGORY_NAMES{"zero", "one", "two", "few", "many", "other"};
constexpr std::string_view OTHER_CATEGORY = "other";
constexpr std::string_view TAG_BREAKS = " \t\r\n>";
constexpr std::size_t MAX_COUNT = 255;
constexpr std::size_t MAX_RANGES = 65535;

struct Element
{
  std::string_view attributes;
  std::string_view body;
};

bool isSpace(char value)
{
  return value == ' ' || value == '\t' || value == '\n' || value == '\r';
}

std::string_view trim(std::string_view text)
{
  while (!text.empty() && isSpace(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && isSpace(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

std::vector<std::string_view> splitWords(std::string_view text)
{
  auto words = std::vector<std::string_view>{};
  auto rest = trim(text);
  while (!rest.empty()) {
    const auto end = std::min(rest.find_first_of(" \t\r\n"), rest.size());
    words.push_back(rest.substr(0, end));
    rest = trim(rest.substr(end));
  }
  return words;
}

std::optional<std::string_view> attributeValue(std::string_view attributes,
                                               std::string_view name)
{
  const auto marker = std::string{name} + "=\"";
  auto position = attributes.find(marker);
  while (position != std::string_view::npos &&
         (position == 0 || attributes[position - 1] != ' ')) {
    position = attributes.find(marker, position + 1);
  }
  if (position == std::string_view::npos) {
    return std::nullopt;
  }
  const auto start = position + marker.size();
  const auto end = attributes.find('"', start);
  if (end == std::string_view::npos) {
    return std::nullopt;
  }
  return attributes.substr(start, end - start);
}

Result<std::string> stripComments(std::string_view xml)
{
  auto result = std::string{};
  auto rest = xml;
  while (true) {
    const auto start = rest.find("<!--");
    if (start == std::string_view::npos) {
      result += rest;
      return result;
    }
    const auto end = rest.find("-->", start);
    if (end == std::string_view::npos) {
      return fail(plural_pack_errors::MALFORMED_XML, "comment");
    }
    result += rest.substr(0, start);
    rest.remove_prefix(end + 3);
  }
}

class ElementScanner
{
public:
  explicit ElementScanner(std::string_view text) : rest_{text} {}

  Result<std::optional<Element>> next(std::string_view name)
  {
    const auto open = "<" + std::string{name};
    auto start = rest_.find(open);
    while (start != std::string_view::npos &&
           (start + open.size() >= rest_.size() ||
            TAG_BREAKS.find(rest_[start + open.size()]) ==
                std::string_view::npos)) {
      start = rest_.find(open, start + 1);
    }
    if (start == std::string_view::npos) {
      return std::optional<Element>{};
    }
    const auto attributesStart = start + open.size();
    const auto tagEnd = rest_.find('>', start);
    if (tagEnd == std::string_view::npos) {
      return fail(plural_pack_errors::MALFORMED_XML, std::string{name});
    }
    const auto closing = "</" + std::string{name} + ">";
    const auto close = rest_.find(closing, tagEnd + 1);
    if (close == std::string_view::npos) {
      return fail(plural_pack_errors::MALFORMED_XML, std::string{name});
    }
    auto element =
        Element{.attributes =
                    rest_.substr(attributesStart, tagEnd - attributesStart),
                .body = rest_.substr(tagEnd + 1, close - tagEnd - 1)};
    rest_.remove_prefix(close + closing.size());
    return std::optional<Element>{element};
  }

private:
  std::string_view rest_;
};

std::optional<std::uint8_t> categoryCode(std::string_view name)
{
  const auto found = std::ranges::find(CATEGORY_NAMES, name);
  if (found == CATEGORY_NAMES.end()) {
    return std::nullopt;
  }
  return static_cast<std::uint8_t>(found - CATEGORY_NAMES.begin());
}

class ByteBuffer
{
public:
  void putUnsigned(std::uint32_t value, std::size_t width)
  {
    for (auto index = std::size_t{0}; index < width; ++index) {
      bytes_.push_back(static_cast<std::uint8_t>(value >> (8 * index)));
    }
  }

  void putBytes(const Bytes& bytes)
  {
    bytes_.insert(bytes_.end(), bytes.begin(), bytes.end());
  }

  void putText(std::string_view text)
  {
    bytes_.insert(bytes_.end(), text.begin(), text.end());
  }

  Bytes take() { return std::move(bytes_); }

private:
  Bytes bytes_;
};

Result<Bytes> encodeRuleSet(std::string_view body)
{
  auto rules = std::map<std::uint8_t, Condition>{};
  auto scanner = ElementScanner{body};
  while (true) {
    auto next = scanner.next("pluralRule");
    if (!next) {
      return tl::unexpected{next.error()};
    }
    const auto element = *next;
    if (!element) {
      break;
    }
    const auto rule = *element;
    const auto count = attributeValue(rule.attributes, "count");
    if (!count) {
      return fail(plural_pack_errors::INVALID_CATEGORY);
    }
    const auto code = categoryCode(*count);
    if (!code) {
      return fail(plural_pack_errors::INVALID_CATEGORY, std::string{*count});
    }
    const auto text = rule.body.substr(0, rule.body.find('@'));
    const auto condition = trim(text);
    if (*count == OTHER_CATEGORY) {
      if (!condition.empty()) {
        return fail(plural_pack_errors::INVALID_RULE, std::string{text});
      }
      continue;
    }
    if (condition.empty()) {
      return fail(plural_pack_errors::INVALID_RULE, std::string{*count});
    }
    auto parsed = parseCondition(condition);
    if (!parsed) {
      return tl::unexpected{parsed.error()};
    }
    if (!rules.try_emplace(*code, std::move(*parsed)).second) {
      return fail(plural_pack_errors::INVALID_CATEGORY, std::string{*count});
    }
  }
  if (rules.size() > MAX_COUNT) {
    return fail(plural_pack_errors::LIMIT_EXCEEDED);
  }
  auto buffer = ByteBuffer{};
  buffer.putUnsigned(static_cast<std::uint32_t>(rules.size()), 1);
  for (const auto& [code, condition] : rules) {
    if (condition.size() > MAX_COUNT) {
      return fail(plural_pack_errors::LIMIT_EXCEEDED);
    }
    buffer.putUnsigned(code, 1);
    buffer.putUnsigned(static_cast<std::uint32_t>(condition.size()), 1);
    for (const auto& group : condition) {
      if (group.size() > MAX_COUNT) {
        return fail(plural_pack_errors::LIMIT_EXCEEDED);
      }
      buffer.putUnsigned(static_cast<std::uint32_t>(group.size()), 1);
      for (const auto& relation : group) {
        if (relation.ranges.size() > MAX_RANGES) {
          return fail(plural_pack_errors::LIMIT_EXCEEDED);
        }
        buffer.putUnsigned(static_cast<std::uint32_t>(relation.operand), 1);
        buffer.putUnsigned(relation.negated ? 1U : 0U, 1);
        buffer.putUnsigned(relation.modulus, 4);
        buffer.putUnsigned(static_cast<std::uint32_t>(relation.ranges.size()),
                           2);
        for (const auto& range : relation.ranges) {
          buffer.putUnsigned(range.low, 4);
          buffer.putUnsigned(range.high, 4);
        }
      }
    }
  }
  return buffer.take();
}

Result<RuleSets> collectRuleSets(std::string_view xml, std::string_view type)
{
  auto stripped = stripComments(xml);
  if (!stripped) {
    return tl::unexpected{stripped.error()};
  }
  auto sets = RuleSets{};
  auto found = false;
  auto plurals = ElementScanner{*stripped};
  while (true) {
    auto next = plurals.next("plurals");
    if (!next) {
      return tl::unexpected{next.error()};
    }
    const auto element = *next;
    if (!element) {
      break;
    }
    const auto block = *element;
    const auto blockType = attributeValue(block.attributes, "type");
    if (!blockType || *blockType != type) {
      continue;
    }
    found = true;
    auto groups = ElementScanner{block.body};
    while (true) {
      auto groupNext = groups.next("pluralRules");
      if (!groupNext) {
        return tl::unexpected{groupNext.error()};
      }
      const auto groupElement = *groupNext;
      if (!groupElement) {
        break;
      }
      const auto rules = *groupElement;
      const auto locales = attributeValue(rules.attributes, "locales");
      if (!locales) {
        return fail(plural_pack_errors::MALFORMED_XML, "pluralRules");
      }
      auto encoded = encodeRuleSet(rules.body);
      if (!encoded) {
        return tl::unexpected{encoded.error()};
      }
      for (const auto word : splitWords(*locales)) {
        auto key = locale_detail::canonicalLocale(word);
        if (!key) {
          return tl::unexpected{key.error()};
        }
        if (key->size() > plural_format::KEY_SIZE) {
          return fail(plural_pack_errors::KEY_TOO_LONG, *key);
        }
        if (!sets.try_emplace(*key, *encoded).second) {
          return fail(plural_pack_errors::DUPLICATE_LOCALE, *key);
        }
      }
    }
  }
  if (!found) {
    return fail(plural_pack_errors::MISSING_PLURALS, std::string{type});
  }
  return sets;
}
}

Result<Bytes> packPlurals(std::string_view cardinalXml,
                          std::string_view ordinalXml)
{
  auto cardinal = collectRuleSets(cardinalXml, "cardinal");
  if (!cardinal) {
    return tl::unexpected{cardinal.error()};
  }
  auto ordinal = collectRuleSets(ordinalXml, "ordinal");
  if (!ordinal) {
    return tl::unexpected{ordinal.error()};
  }
  auto keys = std::set<std::string>{};
  for (const auto& entry : *cardinal) {
    keys.insert(entry.first);
  }
  for (const auto& entry : *ordinal) {
    keys.insert(entry.first);
  }
  const auto empty = Bytes{0};
  auto uniqueSets = std::vector<Bytes>{};
  auto indexOf = std::map<Bytes, std::size_t>{};
  const auto indexFor = [&uniqueSets, &indexOf](const Bytes& set) {
    const auto placed = indexOf.try_emplace(set, uniqueSets.size());
    if (placed.second) {
      uniqueSets.push_back(set);
    }
    return placed.first->second;
  };
  auto entries = std::vector<
      std::pair<std::string, std::pair<std::size_t, std::size_t>>>{};
  for (const auto& key : keys) {
    const auto cardinalSet = cardinal->contains(key) ? (*cardinal)[key] : empty;
    const auto ordinalSet = ordinal->contains(key) ? (*ordinal)[key] : empty;
    entries.emplace_back(key, std::pair{indexFor(cardinalSet),
                                        indexFor(ordinalSet)});
  }
  const auto poolStart =
      plural_format::HEADER_SIZE + entries.size() * plural_format::ENTRY_SIZE;
  auto offsets = std::vector<std::size_t>{};
  auto cursor = poolStart;
  for (const auto& set : uniqueSets) {
    offsets.push_back(cursor);
    cursor += set.size();
  }
  if (cursor > std::numeric_limits<std::uint32_t>::max()) {
    return fail(plural_pack_errors::LIMIT_EXCEEDED);
  }
  auto buffer = ByteBuffer{};
  buffer.putText(plural_format::MAGIC);
  buffer.putUnsigned(plural_format::VERSION, 4);
  buffer.putUnsigned(static_cast<std::uint32_t>(entries.size()), 4);
  for (const auto& [key, sets] : entries) {
    for (auto position = std::size_t{0}; position < plural_format::KEY_SIZE;
         ++position) {
      buffer.putUnsigned(position < key.size()
                             ? static_cast<std::uint8_t>(key[position])
                             : 0U,
                         1);
    }
    buffer.putUnsigned(static_cast<std::uint32_t>(offsets[sets.first]), 4);
    buffer.putUnsigned(static_cast<std::uint32_t>(offsets[sets.second]), 4);
  }
  for (const auto& set : uniqueSets) {
    buffer.putBytes(set);
  }
  return buffer.take();
}
}
