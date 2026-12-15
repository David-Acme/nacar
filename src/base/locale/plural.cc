#include "base/locale/locale-tag.hxx"
#include "base/locale/plural-operands.hxx"
#include "base/locale/plural-table.hxx"

#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/plural.hxx>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar
{
namespace
{
Result<PluralCategory> selectFor(locale_detail::PluralKind kind,
                                 std::string_view locale,
                                 const PluralOperands& operands)
{
  const auto canonical = locale_detail::canonicalLocale(locale);
  if (!canonical) {
    return tl::unexpected{canonical.error()};
  }
  if (!locale_detail::isValidOperands(operands)) {
    return fail(locale_errors::INVALID_OPERAND);
  }
  return locale_detail::selectPluralCategory(
      locale_detail::bundledPlurals(),
      locale_detail::PluralQuery{.kind = kind,
                                 .canonicalLocale = *canonical,
                                 .operands = operands});
}
}

Result<PluralCategory> cardinalCategory(std::string_view locale,
                                        const PluralOperands& operands)
{
  return selectFor(locale_detail::PluralKind::cardinal, locale, operands);
}

Result<PluralCategory> ordinalCategory(std::string_view locale,
                                       const PluralOperands& operands)
{
  return selectFor(locale_detail::PluralKind::ordinal, locale, operands);
}
}
