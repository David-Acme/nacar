#include "base/time/tz-source-windows.hxx"
#include "base/time/tz-source.hxx"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>

namespace
{
using nacar::is;
using nacar::time_errors::INVALID_TIME_ZONE_NAME;
using nacar::time_errors::TZDATA_UNAVAILABLE;
using nacar::time_errors::UNKNOWN_TIME_ZONE;
using nacar::tz_detail::systemZoneData;
using nacar::tz_detail::utf8FromWideText;
using nacar::tz_detail::zoneNameFromWindowsKey;
}

TEST_CASE("an empty Windows time zone key is reported as unavailable tz data")
{
  const auto zone = zoneNameFromWindowsKey(L"");
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
  CHECK(zone.error().detail.find("empty") != std::string::npos);
}

TEST_CASE("a Windows time zone key maps to its CLDR IANA zone")
{
  const auto zone = zoneNameFromWindowsKey(L"Pacific Standard Time");
  REQUIRE(zone.has_value());
  CHECK(*zone == "America/Los_Angeles");
}

TEST_CASE("an unknown Windows time zone key is an unknown zone")
{
  const auto zone = zoneNameFromWindowsKey(L"Not A Windows Zone");
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("a non-ASCII Windows time zone key is an unknown zone")
{
  const auto zone = zoneNameFromWindowsKey(L"Caf\u00e9 Standard Time");
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("a valid UTF-16 environment value converts to UTF-8")
{
  const auto text = utf8FromWideText("TZ", L"Asia/Tokyo");
  REQUIRE(text.has_value());
  CHECK(*text == "Asia/Tokyo");
  const auto empty = utf8FromWideText("TZ", L"");
  REQUIRE(empty.has_value());
  CHECK(empty->empty());
}

TEST_CASE(
    "an environment value that is not valid UTF-16 is an invalid zone name")
{
  const auto text = utf8FromWideText("TZ", std::wstring{L'\xD800'});
  REQUIRE_FALSE(text.has_value());
  CHECK(is(text.error(), INVALID_TIME_ZONE_NAME));
  CHECK(text.error().detail == "TZ is not valid UTF-16");
}

TEST_CASE("system zone data on Windows reads the bundled tzdata whatever the "
          "zone root")
{
  const auto data =
      systemZoneData({.root = std::filesystem::path{"no-such-zone-root"}},
                     "Europe/London");
  REQUIRE(data.has_value());
  CHECK_FALSE(data->empty());
}
