#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string_view>

namespace nacar
{
struct Currency
{
  std::string_view code;
  std::int32_t minorUnits;

  friend bool operator==(const Currency&, const Currency&) = default;
};

namespace currencies
{
inline constexpr Currency ARS{.code = "ARS", .minorUnits = 2};
inline constexpr Currency BHD{.code = "BHD", .minorUnits = 3};
inline constexpr Currency BOB{.code = "BOB", .minorUnits = 2};
inline constexpr Currency BRL{.code = "BRL", .minorUnits = 2};
inline constexpr Currency CAD{.code = "CAD", .minorUnits = 2};
inline constexpr Currency CHF{.code = "CHF", .minorUnits = 2};
inline constexpr Currency CLF{.code = "CLF", .minorUnits = 4};
inline constexpr Currency CLP{.code = "CLP", .minorUnits = 0};
inline constexpr Currency CNY{.code = "CNY", .minorUnits = 2};
inline constexpr Currency COP{.code = "COP", .minorUnits = 2};
inline constexpr Currency CRC{.code = "CRC", .minorUnits = 2};
inline constexpr Currency DOP{.code = "DOP", .minorUnits = 2};
inline constexpr Currency EUR{.code = "EUR", .minorUnits = 2};
inline constexpr Currency GBP{.code = "GBP", .minorUnits = 2};
inline constexpr Currency GTQ{.code = "GTQ", .minorUnits = 2};
inline constexpr Currency HNL{.code = "HNL", .minorUnits = 2};
inline constexpr Currency HUF{.code = "HUF", .minorUnits = 2};
inline constexpr Currency INR{.code = "INR", .minorUnits = 2};
inline constexpr Currency ISK{.code = "ISK", .minorUnits = 0};
inline constexpr Currency JOD{.code = "JOD", .minorUnits = 3};
inline constexpr Currency JPY{.code = "JPY", .minorUnits = 0};
inline constexpr Currency KRW{.code = "KRW", .minorUnits = 0};
inline constexpr Currency KWD{.code = "KWD", .minorUnits = 3};
inline constexpr Currency MXN{.code = "MXN", .minorUnits = 2};
inline constexpr Currency NIO{.code = "NIO", .minorUnits = 2};
inline constexpr Currency OMR{.code = "OMR", .minorUnits = 3};
inline constexpr Currency PAB{.code = "PAB", .minorUnits = 2};
inline constexpr Currency PEN{.code = "PEN", .minorUnits = 2};
inline constexpr Currency PYG{.code = "PYG", .minorUnits = 0};
inline constexpr Currency TND{.code = "TND", .minorUnits = 3};
inline constexpr Currency USD{.code = "USD", .minorUnits = 2};
inline constexpr Currency UYU{.code = "UYU", .minorUnits = 2};
inline constexpr Currency VES{.code = "VES", .minorUnits = 2};
}

Result<Currency> findCurrency(std::string_view code);
}
