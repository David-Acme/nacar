#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <cstdint>
#include <limits>
#include <nacar/base/text/number.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace
{
template <typename T>
concept Parsable =
    requires(std::string_view text) { nacar::toNumber<T>(text); };

static_assert(Parsable<int>);
static_assert(Parsable<double>);
static_assert(!Parsable<bool>);
static_assert(!Parsable<std::string>);
static_assert(!Parsable<const char*>);
static_assert(!Parsable<long double>);
}

TEST_CASE("toNumber parses a signed integer")
{
  CHECK(nacar::toNumber<int>("42") == 42);
  CHECK(nacar::toNumber<int>("-42") == -42);
  CHECK(nacar::toNumber<int>("0") == 0);
  CHECK(nacar::toNumber<int>("-0") == 0);
}

TEST_CASE("toNumber parses leading zeros")
{
  CHECK(nacar::toNumber<int>("00042") == 42);
}

TEST_CASE("toNumber accepts the limits of int")
{
  CHECK(nacar::toNumber<int>("2147483647") == std::numeric_limits<int>::max());
  CHECK(nacar::toNumber<int>("-2147483648") == std::numeric_limits<int>::min());
}

TEST_CASE("toNumber rejects an int one past its limits")
{
  CHECK_FALSE(nacar::toNumber<int>("2147483648").has_value());
  CHECK_FALSE(nacar::toNumber<int>("-2147483649").has_value());
}

TEST_CASE("toNumber accepts the limits of int64")
{
  CHECK(nacar::toNumber<std::int64_t>("9223372036854775807") ==
        std::numeric_limits<std::int64_t>::max());
  CHECK(nacar::toNumber<std::int64_t>("-9223372036854775808") ==
        std::numeric_limits<std::int64_t>::min());
}

TEST_CASE("toNumber rejects an int64 one past its limits")
{
  CHECK_FALSE(nacar::toNumber<std::int64_t>("9223372036854775808").has_value());
  CHECK_FALSE(
      nacar::toNumber<std::int64_t>("-9223372036854775809").has_value());
}

TEST_CASE("toNumber checks the range of narrow integer types")
{
  CHECK(nacar::toNumber<std::uint8_t>("255") == 255);
  CHECK_FALSE(nacar::toNumber<std::uint8_t>("256").has_value());
  CHECK(nacar::toNumber<std::int8_t>("-128") == -128);
  CHECK_FALSE(nacar::toNumber<std::int8_t>("128").has_value());
  CHECK_FALSE(nacar::toNumber<std::int8_t>("-129").has_value());
}

TEST_CASE("toNumber accepts the limits of an unsigned integer")
{
  CHECK(nacar::toNumber<unsigned>("0") == 0U);
  CHECK(nacar::toNumber<unsigned>("4294967295") ==
        std::numeric_limits<unsigned>::max());
  CHECK_FALSE(nacar::toNumber<unsigned>("4294967296").has_value());
}

TEST_CASE("toNumber rejects a minus sign for an unsigned integer")
{
  const auto text = GENERATE(std::string_view{"-1"}, std::string_view{"-0"},
                             std::string_view{"-"});

  CHECK_FALSE(nacar::toNumber<unsigned>(text).has_value());
}

TEST_CASE("toNumber rejects a leading plus sign")
{
  CHECK_FALSE(nacar::toNumber<int>("+1").has_value());
  CHECK_FALSE(nacar::toNumber<unsigned>("+0").has_value());
  CHECK_FALSE(nacar::toNumber<double>("+1.0").has_value());
}

TEST_CASE("toNumber rejects surrounding and inner whitespace")
{
  const auto text = GENERATE(std::string_view{" 1"}, std::string_view{"1 "},
                             std::string_view{"\t1"}, std::string_view{"1\n"},
                             std::string_view{" "}, std::string_view{"1 2"});

  CHECK_FALSE(nacar::toNumber<int>(text).has_value());
  CHECK_FALSE(nacar::toNumber<double>(text).has_value());
}

TEST_CASE("toNumber rejects the empty text")
{
  CHECK_FALSE(nacar::toNumber<int>(std::string_view{}).has_value());
  CHECK_FALSE(nacar::toNumber<double>(std::string_view{}).has_value());
  CHECK_FALSE(nacar::toNumber<unsigned>("").has_value());
}

TEST_CASE("toNumber rejects a lone minus sign")
{
  CHECK_FALSE(nacar::toNumber<int>("-").has_value());
  CHECK_FALSE(nacar::toNumber<double>("-").has_value());
}

TEST_CASE("toNumber rejects trailing text")
{
  const auto text =
      GENERATE(std::string_view{"1x"}, std::string_view{"12abc"},
               std::string_view{"1.0"}, std::string_view{"0x1F"},
               std::string_view{"1_000"}, std::string_view{"1,000"});

  CHECK_FALSE(nacar::toNumber<int>(text).has_value());
}

TEST_CASE("toNumber rejects trailing text after a float")
{
  const auto text = GENERATE(std::string_view{"1.5x"}, std::string_view{"2.5f"},
                             std::string_view{"1e3 "});

  CHECK_FALSE(nacar::toNumber<float>(text).has_value());
}

TEST_CASE("toNumber rejects digits that are not ASCII")
{
  CHECK_FALSE(nacar::toNumber<int>("\xD9\xA1").has_value());
  CHECK_FALSE(nacar::toNumber<int>("\xEF\xBC\x91").has_value());
}

TEST_CASE("toNumber parses a decimal fraction as a double")
{
  CHECK(nacar::toNumber<double>("1.5") == 1.5);
  CHECK(nacar::toNumber<double>("-2.25") == -2.25);
  CHECK(nacar::toNumber<double>("0.1") == 0.1);
}

TEST_CASE("toNumber parses an exponent as a double")
{
  CHECK(nacar::toNumber<double>("1e3") == 1000.0);
  CHECK(nacar::toNumber<double>("1E3") == 1000.0);
  CHECK(nacar::toNumber<double>("1e-3") == 0.001);
}

TEST_CASE("toNumber accepts a decimal point with no digit before or after it")
{
  CHECK(nacar::toNumber<double>(".5") == 0.5);
  CHECK(nacar::toNumber<double>("1.") == 1.0);
}

TEST_CASE("toNumber keeps the sign of negative zero")
{
  const auto value = nacar::toNumber<double>("-0.0").value_or(1.0);

  CHECK(value == 0.0);
  CHECK(std::signbit(value));
}

TEST_CASE("toNumber rejects non-finite floating text")
{
  const auto text =
      GENERATE(std::string_view{"inf"}, std::string_view{"-inf"},
               std::string_view{"infinity"}, std::string_view{"nan"},
               std::string_view{"-nan"}, std::string_view{"nan(1)"});

  CHECK_FALSE(nacar::toNumber<double>(text).has_value());
  CHECK_FALSE(nacar::toNumber<float>(text).has_value());
}

TEST_CASE("toNumber rejects a double beyond its range")
{
  const auto text =
      GENERATE(std::string_view{"1e999"}, std::string_view{"-1e999"},
               std::string_view{"1.8e308"});

  CHECK_FALSE(nacar::toNumber<double>(text).has_value());
}

TEST_CASE("toNumber rejects a value that underflows to zero")
{
  CHECK_FALSE(nacar::toNumber<double>("1e-400").has_value());
}

TEST_CASE("toNumber accepts the largest finite double")
{
  CHECK(nacar::toNumber<double>("1.7976931348623157e308") ==
        std::numeric_limits<double>::max());
}

TEST_CASE(
    "toNumber accepts the largest finite float and rejects a float beyond it")
{
  CHECK(nacar::toNumber<float>("3.4028234663852886e38") ==
        std::numeric_limits<float>::max());
  CHECK_FALSE(nacar::toNumber<float>("3.5e38").has_value());
}

TEST_CASE("toNumber rejects hexadecimal and malformed exponent text")
{
  const auto text = GENERATE(std::string_view{"0x1p3"}, std::string_view{"e5"},
                             std::string_view{"1e"}, std::string_view{"1e+"},
                             std::string_view{"1,5"}, std::string_view{"1.5x"});

  CHECK_FALSE(nacar::toNumber<double>(text).has_value());
}

TEST_CASE("toNumber accepts 1e308 and rejects 1e309")
{
  CHECK(nacar::toNumber<double>("1e308") == 1e308);
  CHECK_FALSE(nacar::toNumber<double>("1e309").has_value());
}

TEST_CASE("toNumber parses subnormal floats and doubles")
{
  CHECK(nacar::toNumber<double>("4.9406564584124654e-324") ==
        std::numeric_limits<double>::denorm_min());
  CHECK(nacar::toNumber<double>("1e-323") ==
        2.0 * std::numeric_limits<double>::denorm_min());
  CHECK(nacar::toNumber<float>("1.4e-45") ==
        std::numeric_limits<float>::denorm_min());
}

TEST_CASE("toNumber rounds an 800-digit mantissa from all of its digits")
{
  CHECK(nacar::toNumber<double>("9007199254740993" + std::string(784, '0') +
                                "e-784") == 9007199254740992.0);
  CHECK(nacar::toNumber<double>("9007199254740993" + std::string(783, '0') +
                                "1e-784") == 9007199254740994.0);
  CHECK(nacar::toNumber<double>("1" + std::string(799, '0') + "e-799") == 1.0);
}
