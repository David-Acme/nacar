#include "compiler/check/check.hxx"
#include "compiler/check/number-literal.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <string_view>

namespace
{
using nacar::check::classifyNumber;
using nacar::check::NumberClass;

void requireLiteral(std::string_view number, std::string_view unit,
                    NumberClass cls, std::int64_t value)
{
  const auto literal = classifyNumber(number, unit);
  CHECK(literal.cls == cls);
  CHECK(literal.value == value);
}
}

TEST_CASE("only a bare zero may omit its unit", "[compiler-check][units]")
{
  requireLiteral("0", "", NumberClass::zero, 0);
  requireLiteral("00", "", NumberClass::missingUnit, 0);
  requireLiteral("0.0", "", NumberClass::missingUnit, 0);
  requireLiteral("1", "", NumberClass::missingUnit, 0);
  requireLiteral("0.5", "", NumberClass::missingUnit, 0);
}

TEST_CASE("dp literals are scaled to micro-dp and reject finer digits",
          "[compiler-check][units]")
{
  requireLiteral("0", "dp", NumberClass::length, 0);
  requireLiteral("1", "dp", NumberClass::length, 1000000);
  requireLiteral("0.5", "dp", NumberClass::length, 500000);
  requireLiteral("1.0000000", "dp", NumberClass::length, 1000000);
  requireLiteral("0.0000001", "dp", NumberClass::notRepresentable, 0);
}

TEST_CASE("duration literals normalise s to ms and reject fractional ms",
          "[compiler-check][units]")
{
  requireLiteral("1", "ms", NumberClass::duration, 1);
  requireLiteral("1.0", "ms", NumberClass::duration, 1);
  requireLiteral("1.5", "ms", NumberClass::notRepresentable, 0);
  requireLiteral("1", "s", NumberClass::duration, 1000);
  requireLiteral("1.5", "s", NumberClass::duration, 1500);
  requireLiteral("1.0000", "s", NumberClass::duration, 1000);
  requireLiteral("1.0005", "s", NumberClass::notRepresentable, 0);
}

TEST_CASE("unknown units and overflowing values are classified",
          "[compiler-check][units]")
{
  requireLiteral("1", "px", NumberClass::unknownUnit, 0);
  requireLiteral("99999999999999999999", "dp", NumberClass::notRepresentable,
                 0);
  requireLiteral("9223372036854", "dp", NumberClass::length,
                 9223372036854000000);
  requireLiteral("9223372036855", "dp", NumberClass::notRepresentable, 0);
}
