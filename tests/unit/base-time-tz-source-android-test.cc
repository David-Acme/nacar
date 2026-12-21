#include "base/time/tz-source-android.hxx"
#include "base/time/tz-source.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>

namespace
{
using nacar::is;
using nacar::time_errors::INVALID_TIME_ZONE_NAME;
using nacar::tz_detail::currentZoneNameIn;
using nacar::tz_detail::systemPropertyValue;

constexpr const char* SDK_VERSION_PROPERTY = "ro.build.version.sdk";
constexpr const char* TIME_ZONE_PROPERTY = "persist.sys.timezone";
constexpr const char* UNSET_PROPERTY = "nacar.tz.surely.unset";
}

TEST_CASE("a system property that is set reads its value through the callback")
{
  const auto sdk = systemPropertyValue(SDK_VERSION_PROPERTY).value_or("");
  CHECK_FALSE(sdk.empty());
  CHECK(sdk.find_first_not_of("0123456789") == std::string::npos);
}

TEST_CASE("a system property that is not set reads as no value")
{
  CHECK_FALSE(systemPropertyValue(UNSET_PROPERTY).has_value());
}

TEST_CASE("without TZ the current zone is the time zone property or UTC")
{
  const auto property = systemPropertyValue(TIME_ZONE_PROPERTY);
  const auto zone = currentZoneNameIn({});
  if (!property || property->empty()) {
    REQUIRE(zone.has_value());
    CHECK(*zone == "UTC");
  }
  else if (zone) {
    CHECK(*zone == *property);
  }
  else {
    CHECK(is(zone.error(), INVALID_TIME_ZONE_NAME));
  }
}
