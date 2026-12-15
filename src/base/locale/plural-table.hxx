#pragma once

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/plural.hxx>
#include <span>
#include <string_view>

namespace nacar::locale_detail
{
enum class PluralKind : std::uint8_t
{
  cardinal,
  ordinal
};

struct PluralQuery
{
  PluralKind kind;
  std::string_view canonicalLocale;
  const PluralOperands& operands;
};

std::span<const std::uint8_t> bundledPlurals();

Result<PluralCategory> selectPluralCategory(std::span<const std::uint8_t> table,
                                            const PluralQuery& query);
}
