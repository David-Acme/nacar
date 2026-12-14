#include <algorithm>
#include <array>
#include <nacar/base/error/result.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <string_view>

namespace nacar
{
namespace
{
constexpr auto CATALOG = std::array<Currency, 33>{
    currencies::ARS, currencies::BHD, currencies::BOB, currencies::BRL,
    currencies::CAD, currencies::CHF, currencies::CLF, currencies::CLP,
    currencies::CNY, currencies::COP, currencies::CRC, currencies::DOP,
    currencies::EUR, currencies::GBP, currencies::GTQ, currencies::HNL,
    currencies::HUF, currencies::INR, currencies::ISK, currencies::JOD,
    currencies::JPY, currencies::KRW, currencies::KWD, currencies::MXN,
    currencies::NIO, currencies::OMR, currencies::PAB, currencies::PEN,
    currencies::PYG, currencies::TND, currencies::USD, currencies::UYU,
    currencies::VES,
};
}

Result<Currency> findCurrency(std::string_view code)
{
  const auto found = std::ranges::find(CATALOG, code, &Currency::code);
  if (found == CATALOG.end()) {
    return fail(money_errors::UNKNOWN_CURRENCY);
  }
  return *found;
}
}
