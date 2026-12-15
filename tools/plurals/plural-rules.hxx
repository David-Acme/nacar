#pragma once

#include "base/locale/plural-format.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::plural_pack
{
struct Range
{
  std::uint32_t low = 0;
  std::uint32_t high = 0;
};

struct Relation
{
  plural_format::Operand operand = plural_format::Operand::n;
  bool negated = false;
  std::uint32_t modulus = plural_format::NO_MODULUS;
  std::vector<Range> ranges;
};

using Group = std::vector<Relation>;
using Condition = std::vector<Group>;

Result<Condition> parseCondition(std::string_view text);
}
