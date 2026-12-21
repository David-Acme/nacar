#include "plurals/plural-rules.hxx"

#include "base/locale/plural-format.hxx"
#include "plurals/plural-pack-errors.hxx"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::plural_pack
{
namespace
{
constexpr std::uint64_t MAX_VALUE = std::numeric_limits<std::uint32_t>::max();

bool isSpace(char value)
{
  return value == ' ' || value == '\t' || value == '\n' || value == '\r';
}

bool isLetter(char value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

class ConditionParser
{
public:
  explicit ConditionParser(std::string_view text) : rest_{text} {}

  Result<Condition> parse()
  {
    auto condition = Condition{};
    while (true) {
      auto group = Group{};
      while (true) {
        auto relation = parseRelation();
        if (!relation) {
          return tl::unexpected{relation.error()};
        }
        group.push_back(std::move(*relation));
        if (!consumeKeyword("and")) {
          break;
        }
      }
      condition.push_back(std::move(group));
      if (!consumeKeyword("or")) {
        break;
      }
    }
    skipSpace();
    if (!rest_.empty()) {
      return invalid();
    }
    return condition;
  }

private:
  Result<Relation> parseRelation()
  {
    skipSpace();
    if (rest_.empty()) {
      return invalid();
    }
    auto relation = Relation{};
    const auto operand = operandOf(rest_.front());
    if (!operand) {
      return invalid();
    }
    relation.operand = *operand;
    rest_.remove_prefix(1);
    if (consume("%")) {
      const auto modulus = number();
      if (!modulus || *modulus == 0) {
        return invalid();
      }
      relation.modulus = *modulus;
    }
    if (consume("!=")) {
      relation.negated = true;
    }
    else if (!consume("=")) {
      return invalid();
    }
    while (true) {
      const auto low = number();
      if (!low) {
        return invalid();
      }
      auto range = Range{.low = *low, .high = *low};
      if (consume("..")) {
        const auto high = number();
        if (!high || *high < *low) {
          return invalid();
        }
        range.high = *high;
      }
      relation.ranges.push_back(range);
      if (!consume(",")) {
        break;
      }
    }
    return relation;
  }

  std::optional<plural_format::Operand> operandOf(char letter) const
  {
    switch (letter) {
      case 'n':
        return plural_format::Operand::n;
      case 'i':
        return plural_format::Operand::i;
      case 'f':
        return plural_format::Operand::f;
      case 't':
        return plural_format::Operand::t;
      case 'v':
        return plural_format::Operand::v;
      case 'w':
        return plural_format::Operand::w;
      case 'c':
      case 'e':
        return plural_format::Operand::c;
      default:
        return std::nullopt;
    }
  }

  std::optional<std::uint32_t> number()
  {
    skipSpace();
    const auto length = digitsLength();
    if (length == 0) {
      return std::nullopt;
    }
    auto value = std::uint64_t{0};
    for (const auto digit : rest_.substr(0, length)) {
      value = value * 10 + static_cast<std::uint64_t>(digit - '0');
      if (value > MAX_VALUE) {
        return std::nullopt;
      }
    }
    rest_.remove_prefix(length);
    return static_cast<std::uint32_t>(value);
  }

  std::size_t digitsLength() const
  {
    auto length = std::size_t{0};
    while (length < rest_.size() && rest_[length] >= '0' &&
           rest_[length] <= '9') {
      ++length;
    }
    return length;
  }

  void skipSpace()
  {
    while (!rest_.empty() && isSpace(rest_.front())) {
      rest_.remove_prefix(1);
    }
  }

  bool consume(std::string_view token)
  {
    skipSpace();
    if (!rest_.starts_with(token)) {
      return false;
    }
    rest_.remove_prefix(token.size());
    return true;
  }

  bool consumeKeyword(std::string_view word)
  {
    skipSpace();
    if (!rest_.starts_with(word)) {
      return false;
    }
    if (rest_.size() > word.size() && isLetter(rest_[word.size()])) {
      return false;
    }
    rest_.remove_prefix(word.size());
    return true;
  }

  static tl::unexpected<Error> invalid()
  {
    return fail(plural_pack_errors::INVALID_RULE);
  }

  std::string_view rest_;
};
}

Result<Condition> parseCondition(std::string_view text)
{
  auto parser = ConditionParser{text};
  auto condition = parser.parse();
  if (!condition) {
    return fail(plural_pack_errors::INVALID_RULE, std::string{text});
  }
  return condition;
}
}
