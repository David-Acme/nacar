#pragma once

#include <cstdint>
#include <nacar/base/locale/plural.hxx>

namespace nacar::locale_detail
{
inline constexpr std::uint32_t MAX_EXPONENT = 18;

bool isValidOperands(const PluralOperands& operands);
}
