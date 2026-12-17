#include "text/fonts/font-axis-values.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <vector>

using nacar::is;
using nacar::text::fonts::convertAxisValues;
using nacar::text::fonts::directWriteTagToOpenType;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::platformReportsNoAxisValues;
using nacar::text::fonts::RawAxisValue;
namespace text_errors = nacar::text_errors;

namespace
{
constexpr auto DW_WGHT = std::uint32_t{0x74686777};
constexpr auto DW_ITAL = std::uint32_t{0x6C617469};
constexpr auto DW_SLNT = std::uint32_t{0x746E6C73};
constexpr auto WGHT = std::uint32_t{0x77676874};
constexpr auto ITAL = std::uint32_t{0x6974616C};
constexpr auto SLNT = std::uint32_t{0x736C6E74};
constexpr auto E_NOTIMPL_HRESULT = static_cast<std::int32_t>(0x80004001U);
constexpr auto E_FAIL_HRESULT = static_cast<std::int32_t>(0x80004005U);
constexpr auto E_INVALIDARG_HRESULT = static_cast<std::int32_t>(0x80070057U);
constexpr auto E_OUTOFMEMORY_HRESULT = static_cast<std::int32_t>(0x8007000EU);
constexpr auto E_ACCESSDENIED_HRESULT = static_cast<std::int32_t>(0x80070005U);
constexpr auto S_OK_HRESULT = std::int32_t{0};
constexpr auto AXIS_LIMIT = std::size_t{16};
}

TEST_CASE("DirectWrite tags are byte-swapped into OpenType order")
{
  CHECK(directWriteTagToOpenType(DW_WGHT) == WGHT);
  CHECK(directWriteTagToOpenType(DW_ITAL) == ITAL);
  CHECK(directWriteTagToOpenType(DW_SLNT) == SLNT);
}

TEST_CASE("tag conversion is its own inverse")
{
  for (const auto tag : {DW_WGHT, DW_ITAL, DW_SLNT, WGHT, ITAL, SLNT}) {
    CHECK(directWriteTagToOpenType(directWriteTagToOpenType(tag)) == tag);
  }
}

TEST_CASE("axis values keep their order, OpenType tags and values")
{
  const auto raw =
      std::array<RawAxisValue, 2>{RawAxisValue{.directWriteTag = DW_WGHT,
                                               .value = 700.0F},
                                  RawAxisValue{.directWriteTag = DW_SLNT,
                                               .value = -14.0F}};
  auto out = FontFile{};
  const auto converted = convertAxisValues(raw, out);
  REQUIRE(converted.has_value());
  REQUIRE(out.axisCount == 2);
  CHECK(out.axes[0].tag == WGHT);
  CHECK(out.axes[0].value == 700.0F);
  CHECK(out.axes[1].tag == SLNT);
  CHECK(out.axes[1].value == -14.0F);
}

TEST_CASE("an empty axis list leaves the file without axis values")
{
  auto out = FontFile{};
  const auto converted = convertAxisValues({}, out);
  REQUIRE(converted.has_value());
  CHECK(out.axisCount == 0);
}

TEST_CASE("sixteen axes are accepted")
{
  auto raw = std::vector<RawAxisValue>(AXIS_LIMIT,
                                       RawAxisValue{.directWriteTag = DW_ITAL,
                                                    .value = 1.0F});
  auto out = FontFile{};
  const auto converted = convertAxisValues(raw, out);
  REQUIRE(converted.has_value());
  CHECK(out.axisCount == AXIS_LIMIT);
}

TEST_CASE("more than sixteen axes are rejected as too many")
{
  auto raw = std::vector<RawAxisValue>(AXIS_LIMIT + 1,
                                       RawAxisValue{.directWriteTag = DW_ITAL,
                                                    .value = 1.0F});
  auto out = FontFile{};
  const auto converted = convertAxisValues(raw, out);
  REQUIRE(!converted.has_value());
  CHECK(is(converted.error(), text_errors::TOO_MANY_AXES));
}

TEST_CASE("only E_NOTIMPL means the platform reports no axis values")
{
  CHECK(platformReportsNoAxisValues(E_NOTIMPL_HRESULT));
  CHECK_FALSE(platformReportsNoAxisValues(E_FAIL_HRESULT));
  CHECK_FALSE(platformReportsNoAxisValues(E_INVALIDARG_HRESULT));
  CHECK_FALSE(platformReportsNoAxisValues(E_OUTOFMEMORY_HRESULT));
  CHECK_FALSE(platformReportsNoAxisValues(E_ACCESSDENIED_HRESULT));
  CHECK_FALSE(platformReportsNoAxisValues(S_OK_HRESULT));
}
