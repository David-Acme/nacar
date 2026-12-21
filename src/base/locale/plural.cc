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
struct PluralSelectSpec
{
  locale_detail::PluralKind kind;
  std::string_view locale;
  const PluralOperands& operands;
};

Result<PluralCategory> selectFor(PluralSelectSpec spec)
{
  const auto canonical = locale_detail::canonicalLocale(spec.locale);
  if (!canonical) {
    return tl::unexpected{canonical.error()};
  }
  if (!locale_detail::isValidOperands(spec.operands)) {
    return fail(locale_errors::INVALID_OPERAND);
  }
  return locale_detail::selectPluralCategory(
      locale_detail::bundledPlurals(),
      locale_detail::PluralQuery{.kind = spec.kind,
                                 .canonicalLocale = *canonical,
                                 .operands = spec.operands});
}
}

Result<PluralCategory> cardinalCategory(std::string_view locale,
                                        const PluralOperands& operands)
{
  return selectFor(PluralSelectSpec{.kind = locale_detail::PluralKind::cardinal,
                                    .locale = locale,
                                    .operands = operands});
}

Result<PluralCategory> ordinalCategory(std::string_view locale,
                                       const PluralOperands& operands)
{
  return selectFor(PluralSelectSpec{.kind = locale_detail::PluralKind::ordinal,
                                    .locale = locale,
                                    .operands = operands});
}
}
