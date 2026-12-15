#include "base/time/tz-source.hxx"
#include "scratch-directory.hxx"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>
#include <system_error>

namespace
{
using nacar::is;
using nacar::test_support::RestoredPermissions;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::toBytes;
using nacar::test_support::writeFile;
using nacar::time_errors::TZDATA_UNAVAILABLE;
using nacar::time_errors::UNKNOWN_TIME_ZONE;
using nacar::tz_detail::currentZoneNameIn;
using nacar::tz_detail::exactZoneFile;
using nacar::tz_detail::systemZoneData;
using nacar::tz_detail::ZoneEnvironment;

constexpr std::string_view LONDON_DATA = "TZif2 London";
constexpr std::string_view TOKYO_DATA = "TZif2 Tokyo";
constexpr std::string_view ZONEINFO = "usr/share/zoneinfo";

void linkLocaltime(const std::filesystem::path& root,
                   const std::filesystem::path& target)
{
  auto error = std::error_code{};
  const auto link = root / "etc/localtime";
  std::filesystem::create_directories(link.parent_path(), error);
  std::filesystem::create_symlink(target, link, error);
}
}

TEST_CASE(
    "system zone data reads the zone file under the root zoneinfo directory")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  const auto data = systemZoneData({.root = scratch.path()}, "Europe/London");
  REQUIRE(data.has_value());
  CHECK(*data == toBytes(LONDON_DATA));
}

TEST_CASE("system zone data prefers TZDIR over the root zoneinfo directory")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Tokyo", LONDON_DATA);
  writeFile(scratch.path() / "alternate/Asia/Tokyo", TOKYO_DATA);
  const auto environment =
      ZoneEnvironment{.root = scratch.path(),
                      .tzdir = (scratch.path() / "alternate").string()};
  const auto data = systemZoneData(environment, "Asia/Tokyo");
  REQUIRE(data.has_value());
  CHECK(*data == toBytes(TOKYO_DATA));
}

TEST_CASE("system zone data reports a missing zoneinfo directory")
{
  const auto scratch = ScratchDirectory{};
  const auto data = systemZoneData({.root = scratch.path()}, "Europe/London");
  REQUIRE_FALSE(data.has_value());
  CHECK(is(data.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("system zone data reports a zone name with no file as unknown")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  const auto missing =
      systemZoneData({.root = scratch.path()}, "Europe/Nowhere");
  REQUIRE_FALSE(missing.has_value());
  CHECK(is(missing.error(), UNKNOWN_TIME_ZONE));
  const auto directory = systemZoneData({.root = scratch.path()}, "Europe");
  REQUIRE_FALSE(directory.has_value());
  CHECK(is(directory.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("current zone follows the /etc/localtime link into zoneinfo")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "/usr/share/zoneinfo/Europe/Madrid");
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(*zone == "Europe/Madrid");
}

TEST_CASE("current zone takes the name after the last zoneinfo directory")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "/opt/zoneinfo/share/zoneinfo/Europe/Paris");
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(*zone == "Europe/Paris");
}

TEST_CASE("current zone accepts a relative localtime link into a zoneinfo copy")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "../usr/share/zoneinfo/posix/Asia/Tokyo");
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(*zone == "posix/Asia/Tokyo");
}

TEST_CASE("current zone reports a missing /etc/localtime instead of crashing")
{
  const auto scratch = ScratchDirectory{};
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("current zone reports a localtime file that is not a link")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("current zone reports a localtime link outside a zoneinfo directory")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "/opt/Europe/Madrid");
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("current zone rejects a localtime link whose name is unsafe")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "/usr/share/zoneinfo/../passwd");
  const auto zone = currentZoneNameIn({.root = scratch.path()});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME));
}

TEST_CASE("TZ takes precedence over the localtime link")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "/usr/share/zoneinfo/Europe/Madrid");
  const auto zone = currentZoneNameIn(
      {.root = scratch.path(), .tz = std::string{"Asia/Tokyo"}});
  REQUIRE(zone.has_value());
  CHECK(*zone == "Asia/Tokyo");
}

TEST_CASE("system zone data reports an unreadable zone file")
{
  const auto scratch = ScratchDirectory{};
  const auto zone = scratch.path() / ZONEINFO / "Europe/London";
  writeFile(zone, LONDON_DATA);
  const auto restore = RestoredPermissions{zone};
  std::filesystem::permissions(zone, std::filesystem::perms::none);
  if (std::ifstream{zone}.is_open()) {
    SKIP("the process can still read a file without read permission");
  }
  const auto data = systemZoneData({.root = scratch.path()}, "Europe/London");
  REQUIRE_FALSE(data.has_value());
  CHECK(is(data.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("exact zone file returns the path whose spelling matches the name")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  const auto file = exactZoneFile(scratch.path() / ZONEINFO, "Europe/London");
  REQUIRE(file.has_value());
  CHECK(file.value_or(std::filesystem::path{}) ==
        scratch.path() / ZONEINFO / "Europe/London");
}

TEST_CASE("exact zone file rejects a name whose spelling differs from the file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  for (const auto name :
       {std::string_view{"europe/london"}, std::string_view{"Europe/london"},
        std::string_view{"EUROPE/LONDON"}, std::string_view{"Europe/LONDON"}}) {
    CHECK_FALSE(exactZoneFile(scratch.path() / ZONEINFO, name).has_value());
  }
}

TEST_CASE("exact zone file refuses dot components even though the file exists")
{
  const auto scratch = ScratchDirectory{};
  const auto zoneinfo = scratch.path() / ZONEINFO;
  writeFile(zoneinfo / "Europe/London", LONDON_DATA);
  REQUIRE(exactZoneFile(zoneinfo, "Europe/London").has_value());
  for (const auto name : {std::string_view{"Europe/../Europe/London"},
                          std::string_view{"./Europe/London"},
                          std::string_view{"Europe/./London"}}) {
    CHECK_FALSE(exactZoneFile(zoneinfo, name).has_value());
  }
}

TEST_CASE("exact zone file follows a link and rejects directories and misses")
{
  const auto scratch = ScratchDirectory{};
  const auto zoneinfo = scratch.path() / ZONEINFO;
  writeFile(zoneinfo / "America/New_York", LONDON_DATA);
  auto error = std::error_code{};
  std::filesystem::create_directories(zoneinfo / "US", error);
  std::filesystem::create_symlink("../America/New_York",
                                  zoneinfo / "US/Eastern", error);
  CHECK(exactZoneFile(zoneinfo, "US/Eastern").has_value());
  CHECK_FALSE(exactZoneFile(zoneinfo, "America").has_value());
  CHECK_FALSE(exactZoneFile(zoneinfo, "America/Chicago").has_value());
  CHECK_FALSE(exactZoneFile(zoneinfo, "America/New_York/x").has_value());
  CHECK_FALSE(exactZoneFile(zoneinfo, "America/").has_value());
  CHECK_FALSE(
      exactZoneFile(scratch.path() / "absent", "America/New_York").has_value());
}
