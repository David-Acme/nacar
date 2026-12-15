#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <span>
#include <string>

namespace
{
constexpr auto CURRENCIES = std::to_array({
    nacar::currencies::ARS, nacar::currencies::BHD, nacar::currencies::BOB,
    nacar::currencies::BRL, nacar::currencies::CAD, nacar::currencies::CHF,
    nacar::currencies::CLF, nacar::currencies::CLP, nacar::currencies::CNY,
    nacar::currencies::COP, nacar::currencies::CRC, nacar::currencies::DOP,
    nacar::currencies::EUR, nacar::currencies::GBP, nacar::currencies::GTQ,
    nacar::currencies::HNL, nacar::currencies::HUF, nacar::currencies::INR,
    nacar::currencies::ISK, nacar::currencies::JOD, nacar::currencies::JPY,
    nacar::currencies::KRW, nacar::currencies::KWD, nacar::currencies::MXN,
    nacar::currencies::NIO, nacar::currencies::OMR, nacar::currencies::PAB,
    nacar::currencies::PEN, nacar::currencies::PYG, nacar::currencies::TND,
    nacar::currencies::USD, nacar::currencies::UYU, nacar::currencies::VES,
});

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  if (size == 0) {
    return 0;
  }
  const auto currencies = std::span{CURRENCIES};
  const auto currency =
      currencies[static_cast<std::size_t>(data[0]) % currencies.size()];
  const auto text = std::string(data + 1, data + size);
  const auto money = nacar::parseMoney(text, currency);
  if (!money) {
    require(nacar::is(money.error(), nacar::money_errors::INVALID_AMOUNT) ||
            nacar::is(money.error(), nacar::money_errors::ARITHMETIC_OVERFLOW));
    return 0;
  }
  const auto formatted = nacar::formatMoneyPlain(*money);
  require(formatted.has_value());
  const auto again = nacar::parseMoney(*formatted, currency);
  require(again.has_value() && *again == *money);
  return 0;
}
