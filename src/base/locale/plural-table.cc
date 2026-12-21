#include "base/locale/plural-table.hxx"

#include "base/locale/plural-format.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar::locale_detail
{
namespace
{
using Bytes = std::span<const std::uint8_t>;

struct Entry
{
  std::size_t cardinal = 0;
  std::size_t ordinal = 0;
};

struct Decimal
{
  std::string integer;
  std::string fraction;
};

struct RuleSetQuery
{
  Bytes table;
  std::size_t offset;
  const PluralOperands& operands;
};

tl::unexpected<Error> invalidTable()
{
  return fail(locale_errors::INVALID_TABLE);
}

class Cursor
{
public:
  Cursor(Bytes bytes, std::size_t offset) : bytes_{bytes}, offset_{offset} {}

  Result<std::uint32_t> read(std::size_t width)
  {
    if (offset_ > bytes_.size() || bytes_.size() - offset_ < width) {
      return invalidTable();
    }
    auto value = std::uint32_t{0};
    for (auto index = std::size_t{0}; index < width; ++index) {
      value |= static_cast<std::uint32_t>(bytes_[offset_ + index])
               << (8 * index);
    }
    offset_ += width;
    return value;
  }

private:
  Bytes bytes_;
  std::size_t offset_;
};

std::string entryKey(Bytes entry)
{
  auto key = std::string{};
  for (const auto byte : entry.first(plural_format::KEY_SIZE)) {
    if (byte == 0) {
      break;
    }
    key.push_back(static_cast<char>(byte));
  }
  return key;
}

Result<std::optional<Entry>> findEntry(Bytes table, std::string_view key)
{
  if (table.size() < plural_format::HEADER_SIZE ||
      !std::ranges::equal(table.first(plural_format::MAGIC.size()),
                          plural_format::MAGIC,
                          [](std::uint8_t value, char expected) {
                            return static_cast<char>(value) == expected;
                          })) {
    return invalidTable();
  }
  auto header = Cursor{table, plural_format::MAGIC.size()};
  const auto version = header.read(4);
  if (!version || *version != plural_format::VERSION) {
    return invalidTable();
  }
  const auto count = header.read(4);
  if (!count) {
    return invalidTable();
  }
  const auto entriesEnd =
      static_cast<std::uint64_t>(plural_format::HEADER_SIZE) +
      static_cast<std::uint64_t>(*count) * plural_format::ENTRY_SIZE;
  if (entriesEnd > table.size()) {
    return invalidTable();
  }
  auto low = std::size_t{0};
  auto high = static_cast<std::size_t>(*count);
  while (low < high) {
    const auto middle = low + (high - low) / 2;
    const auto entry = table.subspan(plural_format::HEADER_SIZE +
                                         middle * plural_format::ENTRY_SIZE,
                                     plural_format::ENTRY_SIZE);
    const auto name = entryKey(entry);
    if (name == key) {
      auto offsets = Cursor{entry, plural_format::KEY_SIZE};
      const auto cardinal = offsets.read(4);
      const auto ordinal = offsets.read(4);
      if (!cardinal || !ordinal) {
        return invalidTable();
      }
      return Entry{.cardinal = *cardinal, .ordinal = *ordinal};
    }
    if (name < key) {
      low = middle + 1;
    }
    else {
      high = middle;
    }
  }
  return std::nullopt;
}

int compareDigits(std::string_view digits, std::uint32_t value)
{
  const auto first = digits.find_first_not_of('0');
  const auto significant = first == std::string_view::npos
                               ? std::string_view{}
                               : digits.substr(first);
  if (significant.size() > 10) {
    return 1;
  }
  auto number = std::uint64_t{0};
  for (const auto digit : significant) {
    number = number * 10 + static_cast<std::uint64_t>(digit - '0');
  }
  if (number < value) {
    return -1;
  }
  return number > value ? 1 : 0;
}

std::string remainder(std::string_view digits, std::uint32_t modulus)
{
  auto result = std::uint64_t{0};
  for (const auto digit : digits) {
    result = (result * 10 + static_cast<std::uint64_t>(digit - '0')) % modulus;
  }
  return std::to_string(result);
}

std::string trimmedFraction(const std::string& fraction)
{
  const auto last = fraction.find_last_not_of('0');
  return last == std::string::npos ? std::string{}
                                   : fraction.substr(0, last + 1);
}

Decimal operandValue(plural_format::Operand operand,
                     const PluralOperands& operands)
{
  switch (operand) {
    case plural_format::Operand::n:
      return Decimal{.integer = operands.integer,
                     .fraction = operands.fraction};
    case plural_format::Operand::i:
      return Decimal{.integer = operands.integer, .fraction = {}};
    case plural_format::Operand::f:
      return Decimal{.integer = operands.fraction, .fraction = {}};
    case plural_format::Operand::t:
      return Decimal{.integer = trimmedFraction(operands.fraction),
                     .fraction = {}};
    case plural_format::Operand::v:
      return Decimal{.integer = std::to_string(operands.fraction.size()),
                     .fraction = {}};
    case plural_format::Operand::w:
      return Decimal{.integer = std::to_string(
                         trimmedFraction(operands.fraction).size()),
                     .fraction = {}};
    case plural_format::Operand::c:
      return Decimal{.integer = std::to_string(operands.exponent),
                     .fraction = {}};
  }
  return Decimal{};
}

Result<bool> relationHolds(Cursor& cursor, const PluralOperands& operands)
{
  const auto operand = cursor.read(1);
  const auto negated = cursor.read(1);
  const auto modulus = cursor.read(4);
  const auto rangeCount = cursor.read(2);
  if (!operand || !negated || !modulus || !rangeCount ||
      *operand >= plural_format::OPERAND_COUNT || *negated > 1) {
    return invalidTable();
  }
  auto value =
      operandValue(static_cast<plural_format::Operand>(*operand), operands);
  if (*modulus != plural_format::NO_MODULUS) {
    value.integer = remainder(value.integer, *modulus);
  }
  auto inRange = false;
  for (auto range = std::uint32_t{0}; range < *rangeCount; ++range) {
    const auto low = cursor.read(4);
    const auto high = cursor.read(4);
    if (!low || !high) {
      return invalidTable();
    }
    if (compareDigits(value.integer, *low) >= 0 &&
        compareDigits(value.integer, *high) <= 0) {
      inRange = true;
    }
  }
  const auto integral =
      value.fraction.find_first_not_of('0') == std::string::npos;
  return (integral && inRange) != (*negated == 1);
}

Result<PluralCategory> evaluateRuleSet(const RuleSetQuery& query)
{
  auto cursor = Cursor{query.table, query.offset};
  const auto ruleCount = cursor.read(1);
  if (!ruleCount) {
    return tl::unexpected{ruleCount.error()};
  }
  for (auto rule = std::uint32_t{0}; rule < *ruleCount; ++rule) {
    const auto category = cursor.read(1);
    const auto groupCount = cursor.read(1);
    if (!category || !groupCount ||
        *category >= plural_format::CATEGORY_COUNT) {
      return invalidTable();
    }
    for (auto group = std::uint32_t{0}; group < *groupCount; ++group) {
      const auto relationCount = cursor.read(1);
      if (!relationCount) {
        return invalidTable();
      }
      auto holds = true;
      for (auto relation = std::uint32_t{0}; relation < *relationCount;
           ++relation) {
        const auto result = relationHolds(cursor, query.operands);
        if (!result) {
          return tl::unexpected{result.error()};
        }
        holds = holds && *result;
      }
      if (holds) {
        return static_cast<PluralCategory>(*category);
      }
    }
  }
  return PluralCategory::other;
}
}

Result<PluralCategory> selectPluralCategory(Bytes table,
                                            const PluralQuery& query)
{
  auto key = std::string{query.canonicalLocale};
  while (true) {
    const auto entry = findEntry(table, key);
    if (!entry) {
      return tl::unexpected{entry.error()};
    }
    const auto found = *entry;
    if (found.has_value()) {
      return evaluateRuleSet(
          RuleSetQuery{.table = table,
                       .offset = query.kind == PluralKind::cardinal
                                     ? found->cardinal
                                     : found->ordinal,
                       .operands = query.operands});
    }
    const auto dash = key.rfind('-');
    if (dash == std::string::npos) {
      return PluralCategory::other;
    }
    key.resize(dash);
  }
}
}
