#include "base/time/environment.hxx"
#include "base/time/tz-source.hxx"
#include "base/time/tzdata/windows-zones.hxx"
#include "base/time/tzif.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::is;
using nacar::Result;
using nacar::time_errors::INVALID_TIME_ZONE_NAME;
using nacar::time_errors::TZDATA_UNAVAILABLE;
using nacar::time_errors::UNKNOWN_TIME_ZONE;
using nacar::tz_detail::bundledTzdata;
using nacar::tz_detail::currentZoneName;
using nacar::tz_detail::currentZoneNameIn;
using nacar::tz_detail::environmentText;
using nacar::tz_detail::ianaZoneForWindowsKey;
using nacar::tz_detail::isValidZoneName;
using nacar::tz_detail::loadZoneData;
using nacar::tz_detail::parseTzif;
using nacar::tz_detail::processEnvironment;
using nacar::tz_detail::zoneDataFromTzdata;
using nacar::tz_detail::ZoneEnvironment;

constexpr std::string_view TZIF_MAGIC = "TZif";
constexpr std::string_view PACKED_VERSION = "tzdata2026f";
constexpr std::size_t PACKED_VERSION_FIELD = 12;

std::string repeated(char value, std::size_t count)
{
  auto text = std::string{};
  text.assign(count, value);
  return text;
}

std::string joinedWithSlash(std::initializer_list<std::string> parts)
{
  auto joined = std::string{};
  for (const auto& part : parts) {
    if (!joined.empty()) {
      joined.append("/");
    }
    joined.append(part);
  }
  return joined;
}

bool startsWith(std::span<const std::uint8_t> bytes, std::string_view prefix)
{
  if (bytes.size() < prefix.size()) {
    return false;
  }
  for (auto index = std::size_t{0}; index < prefix.size(); ++index) {
    if (static_cast<char>(bytes[index]) != prefix[index]) {
      return false;
    }
  }
  return true;
}

Result<std::vector<std::uint8_t>> bundledZoneData(std::string_view ianaName)
{
  return zoneDataFromTzdata(bundledTzdata(), ianaName);
}
}

TEST_CASE("zone names accept IANA names and legacy names with digits")
{
  CHECK(isValidZoneName("Europe/London"));
  CHECK(isValidZoneName("UTC"));
  CHECK(isValidZoneName("EST5EDT"));
  CHECK(isValidZoneName("Etc/GMT+12"));
  CHECK(isValidZoneName("Etc/GMT-0"));
  CHECK(isValidZoneName("America/Port-au-Prince"));
  CHECK(isValidZoneName("America/Argentina/ComodRivadavia"));
  CHECK(isValidZoneName("America/Fort_Wayne"));
  CHECK(isValidZoneName("Europe/Zurich"));
  CHECK(isValidZoneName("a.b"));
  CHECK(isValidZoneName("posix/Asia/Tokyo"));
}

TEST_CASE("zone names reject paths, empty components and dot components")
{
  CHECK_FALSE(isValidZoneName("../../etc/passwd"));
  CHECK_FALSE(isValidZoneName("/abs"));
  CHECK_FALSE(isValidZoneName("abs/"));
  CHECK_FALSE(isValidZoneName("a//b"));
  CHECK_FALSE(isValidZoneName(""));
  CHECK_FALSE(isValidZoneName("."));
  CHECK_FALSE(isValidZoneName(".."));
  CHECK_FALSE(isValidZoneName("a/."));
  CHECK_FALSE(isValidZoneName("a/.."));
  CHECK_FALSE(isValidZoneName("../a"));
  CHECK_FALSE(isValidZoneName("a/-b"));
  CHECK_FALSE(isValidZoneName("-a"));
}

TEST_CASE("zone names reject NUL bytes, backslashes, spaces and non-ASCII")
{
  CHECK_FALSE(isValidZoneName(std::string_view{"a\0b", 3}));
  CHECK_FALSE(isValidZoneName(std::string_view{"\0", 1}));
  CHECK_FALSE(isValidZoneName("a\\b"));
  CHECK_FALSE(isValidZoneName("a b"));
  CHECK_FALSE(isValidZoneName("a:b"));
  CHECK_FALSE(isValidZoneName("a%2e"));
  CHECK_FALSE(isValidZoneName("Europe/London "));
  CHECK_FALSE(isValidZoneName("Caf\xC3\xA9"));
  CHECK_FALSE(isValidZoneName("\xFF"));
}

TEST_CASE("zone names respect the packed index and component length limits")
{
  const auto fourteen = repeated('b', 14);
  CHECK(
      isValidZoneName(joinedWithSlash({fourteen, fourteen, repeated('c', 9)})));
  CHECK_FALSE(isValidZoneName(
      joinedWithSlash({fourteen, fourteen, repeated('c', 10)})));
  CHECK(isValidZoneName(repeated('b', 14)));
  CHECK_FALSE(isValidZoneName(repeated('b', 15)));
  CHECK_FALSE(isValidZoneName("a/" + repeated('b', 15)));
  CHECK_FALSE(isValidZoneName(
      joinedWithSlash({fourteen, fourteen, "c", repeated('d', 14)})));
}

TEST_CASE("loadZoneData rejects unsafe names before any file is read")
{
  for (const auto name :
       {std::string_view{"../../etc/passwd"}, std::string_view{"/abs"},
        std::string_view{"a//b"}, std::string_view{"."}, std::string_view{""},
        std::string_view{"a\\b"}}) {
    const auto result = loadZoneData(name);
    REQUIRE_FALSE(result.has_value());
    CHECK(is(result.error(), INVALID_TIME_ZONE_NAME));
  }
}

TEST_CASE("bundled tzdata is the pinned packed release")
{
  const auto bytes = bundledTzdata();
  REQUIRE(bytes.size() > PACKED_VERSION_FIELD);
  CHECK(startsWith(bytes, PACKED_VERSION));
  CHECK(bytes[PACKED_VERSION_FIELD - 1] == 0);
}

TEST_CASE("bundled zone data holds TZif files for zones and links")
{
  for (const auto name :
       {std::string_view{"Europe/London"}, std::string_view{"America/New_York"},
        std::string_view{"Pacific/Chatham"}, std::string_view{"Etc/UTC"},
        std::string_view{"US/Pacific"}}) {
    const auto data = bundledZoneData(name);
    REQUIRE(data.has_value());
    CHECK(startsWith(*data, TZIF_MAGIC));
    CHECK(parseTzif(*data).has_value());
  }
}

TEST_CASE("bundled zone data reports a valid name missing from the bundle")
{
  const auto data = bundledZoneData("Etc/Nowhere");
  REQUIRE_FALSE(data.has_value());
  CHECK(is(data.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("loadZoneData reports unsafe names without reaching a data source")
{
  const auto result = loadZoneData("../zoneinfo/Europe/London");
  REQUIRE_FALSE(result.has_value());
  CHECK(is(result.error(), INVALID_TIME_ZONE_NAME));
}

TEST_CASE("TZ names the current zone when it is set")
{
  const auto environment = ZoneEnvironment{.tz = std::string{"Europe/Madrid"}};
  const auto zone = currentZoneNameIn(environment);
  REQUIRE(zone.has_value());
  CHECK(*zone == "Europe/Madrid");
}

TEST_CASE("TZ accepts a leading colon and an empty value means UTC")
{
  const auto colon = currentZoneNameIn({.tz = std::string{":Asia/Tokyo"}});
  REQUIRE(colon.has_value());
  CHECK(*colon == "Asia/Tokyo");
  const auto empty = currentZoneNameIn({.tz = std::string{}});
  REQUIRE(empty.has_value());
  CHECK(*empty == "UTC");
}

TEST_CASE("TZ with an unsafe or unsupported value is an error")
{
  for (const auto& value :
       {std::string{"../etc/passwd"}, std::string{":"}, std::string{"::UTC"},
        std::string{"a b"}, std::string{"a/"}, std::string{"UTC+ 3"},
        std::string{"<+0330>"}, std::string{"Europe/London "}}) {
    const auto zone = currentZoneNameIn({.tz = value});
    REQUIRE_FALSE(zone.has_value());
    CHECK(is(zone.error(), INVALID_TIME_ZONE_NAME));
  }
}

TEST_CASE("TZ names a POSIX rule string by its own text")
{
  for (const auto& rule : {std::string{"EST5EDT,M3.2.0,M11.1.0"},
                           std::string{"UTC+3"}, std::string{"<+0330>-3:30"}}) {
    const auto zone = currentZoneNameIn({.tz = rule});
    REQUIRE(zone.has_value());
    CHECK(*zone == rule);
  }
}

TEST_CASE("TZ names a zone file path by the zone name after zoneinfo")
{
  const auto tokyo =
      currentZoneNameIn({.tz = std::string{"/usr/share/zoneinfo/Asia/Tokyo"}});
  REQUIRE(tokyo.has_value());
  CHECK(*tokyo == "Asia/Tokyo");
  const auto colon = currentZoneNameIn(
      {.tz = std::string{":/usr/share/zoneinfo/posix/Asia/Tokyo"}});
  REQUIRE(colon.has_value());
  CHECK(*colon == "posix/Asia/Tokyo");
}

TEST_CASE("TZ keeps the whole path as the name when no zone name follows "
          "zoneinfo")
{
  for (const auto& path :
       {std::string{"/etc/localtime"}, std::string{"/usr/share/zoneinfo/"},
        std::string{"/usr/share/zoneinfo/../passwd"},
        std::string{"/opt/tz/custom"}}) {
    const auto zone = currentZoneNameIn({.tz = path});
    REQUIRE(zone.has_value());
    CHECK(*zone == path);
  }
}

TEST_CASE("the current zone is a valid name or a reported failure")
{
  const auto zone = currentZoneName();
  if (zone.has_value()) {
    CHECK(isValidZoneName(*zone));
  }
  else {
    CHECK((is(zone.error(), TZDATA_UNAVAILABLE) ||
           is(zone.error(), INVALID_TIME_ZONE_NAME) ||
           is(zone.error(), UNKNOWN_TIME_ZONE)));
  }
}

TEST_CASE("every Windows zone key maps to a bundled IANA zone")
{
  for (const auto& mapping : nacar::tz_detail::WINDOWS_ZONES) {
    CHECK(isValidZoneName(mapping.ianaName));
    const auto mapped = ianaZoneForWindowsKey(mapping.windowsName);
    REQUIRE(mapped.has_value());
    CHECK(mapped == std::optional<std::string_view>{mapping.ianaName});
    CHECK(bundledZoneData(mapping.ianaName).has_value());
  }
}

TEST_CASE("Windows zone keys map to the territory 001 IANA names")
{
  CHECK(ianaZoneForWindowsKey("Pacific Standard Time") ==
        std::optional<std::string_view>{"America/Los_Angeles"});
  CHECK(ianaZoneForWindowsKey("W. Europe Standard Time") ==
        std::optional<std::string_view>{"Europe/Berlin"});
  CHECK(ianaZoneForWindowsKey("Dateline Standard Time") ==
        std::optional<std::string_view>{"Etc/GMT+12"});
  CHECK_FALSE(ianaZoneForWindowsKey("Not A Windows Zone").has_value());
}

TEST_CASE("zone data from a corrupt packed tzdata is an error")
{
  const auto corrupt = std::array<std::uint8_t, 4>{'j', 'u', 'n', 'k'};
  const auto data = zoneDataFromTzdata(corrupt, "Europe/London");
  CHECK_FALSE(data.has_value());
}

TEST_CASE("loadZoneData returns TZif data or a known error for a valid name")
{
  const auto loaded = loadZoneData("Europe/London");
  if (loaded) {
    CHECK(startsWith(*loaded, TZIF_MAGIC));
  }
  else {
    CHECK((is(loaded.error(), TZDATA_UNAVAILABLE) ||
           is(loaded.error(), UNKNOWN_TIME_ZONE)));
  }
}

TEST_CASE("an unset environment variable reads as no value")
{
  const auto unset = environmentText("NACAR_P10_SURELY_UNSET");
  REQUIRE(unset.has_value());
  CHECK_FALSE(unset->has_value());
}

namespace
{
Result<std::optional<std::string>> unreadableTzReader(const char* name)
{
  if (std::string_view{name} == "TZ") {
    return nacar::fail(INVALID_TIME_ZONE_NAME, "TZ is not valid UTF-16");
  }
  return std::nullopt;
}

Result<std::optional<std::string>> utcTzReader(const char* name)
{
  if (std::string_view{name} == "TZ") {
    return std::optional<std::string>{"UTC"};
  }
  return std::nullopt;
}

Result<std::optional<std::string>> unreadableTzdirReader(const char* name)
{
  if (std::string_view{name} == "TZDIR") {
    return nacar::fail(INVALID_TIME_ZONE_NAME, "TZDIR is not valid UTF-16");
  }
  return std::nullopt;
}

Result<std::optional<std::string>>
utcWithUnreadableTzdirReader(const char* name)
{
  if (std::string_view{name} == "TZ") {
    return std::optional<std::string>{"UTC"};
  }
  return unreadableTzdirReader(name);
}
}

TEST_CASE(
    "processEnvironment fails when TZ cannot be read instead of ignoring it")
{
  const auto environment = processEnvironment(unreadableTzReader);
  REQUIRE_FALSE(environment.has_value());
  CHECK(is(environment.error(), INVALID_TIME_ZONE_NAME));
}

TEST_CASE("processEnvironment ignores an unreadable TZDIR when TZ is valid")
{
  const auto environment = processEnvironment(utcWithUnreadableTzdirReader);
  REQUIRE(environment.has_value());
  REQUIRE(environment->tz.has_value());
  CHECK(environment->tz.value_or("") == "UTC");
  CHECK_FALSE(environment->tzdir.has_value());
}

TEST_CASE("processEnvironment ignores an unreadable TZDIR when TZ is unset")
{
  const auto environment = processEnvironment(unreadableTzdirReader);
  REQUIRE(environment.has_value());
  CHECK_FALSE(environment->tz.has_value());
  CHECK_FALSE(environment->tzdir.has_value());
}

TEST_CASE("processEnvironment passes the TZ value it reads")
{
  const auto environment = processEnvironment(utcTzReader);
  REQUIRE(environment.has_value());
  REQUIRE(environment->tz.has_value());
  CHECK(environment->tz.value_or("") == "UTC");
  CHECK_FALSE(environment->tzdir.has_value());
}

TEST_CASE("a system zone for an empty TZ value is UTC")
{
  const auto zone = nacar::tz_detail::currentSystemZone({.tz = std::string{}});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "UTC");
}

TEST_CASE("a system zone rejects a TZ value that is neither a name nor a rule")
{
  const auto zone =
      nacar::tz_detail::currentSystemZone({.tz = std::string{"a b"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), INVALID_TIME_ZONE_NAME));
}
