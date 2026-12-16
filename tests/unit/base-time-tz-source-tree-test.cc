#include "base/time/tz-source.hxx"
#include "scratch-directory.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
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
using nacar::time_errors::INVALID_TZIF;
using nacar::time_errors::TZDATA_UNAVAILABLE;
using nacar::time_errors::UNKNOWN_TIME_ZONE;
using nacar::tz_detail::currentSystemZone;
using nacar::tz_detail::currentZoneNameIn;
using nacar::tz_detail::exactZoneFile;
using nacar::tz_detail::LOCALTIME_IS_FILE;
using nacar::tz_detail::MAX_SEARCH_ENTRIES;
using nacar::tz_detail::MAX_TZIF_FILE_SIZE;
using nacar::tz_detail::readZoneFile;
using nacar::tz_detail::systemZoneData;
using nacar::tz_detail::SystemZoneForm;
using nacar::tz_detail::ZoneEnvironment;

constexpr std::string_view LONDON_DATA = "TZif2 London";
constexpr std::string_view TOKYO_DATA = "TZif2 Tokyo";
constexpr std::string_view ZONEINFO = "usr/share/zoneinfo";
constexpr std::string_view NESTED_ZONE_DIRECTORY = "Africa";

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
  CHECK(is(zone.error(), LOCALTIME_IS_FILE));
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

TEST_CASE("system zone data loads the target of a tzdata.zi link whose file is "
          "missing")
{
  const auto scratch = ScratchDirectory{};
  const auto zoneinfo = scratch.path() / ZONEINFO;
  writeFile(zoneinfo / "Europe/London", LONDON_DATA);
  writeFile(zoneinfo / "tzdata.zi", "# backward names\nL Europe/London GB\n");
  const auto data = systemZoneData({.root = scratch.path()}, "GB");
  REQUIRE(data.has_value());
  CHECK(*data == toBytes(LONDON_DATA));
}

TEST_CASE("system zone data reports a tzdata.zi link whose target has no file "
          "as unknown")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "tzdata.zi",
            "L America/Chicago US/Central\n");
  const auto data = systemZoneData({.root = scratch.path()}, "US/Central");
  REQUIRE_FALSE(data.has_value());
  CHECK(is(data.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("system zone data reports a tzdata.zi link loop as unknown")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "tzdata.zi",
            "L Loop/B Loop/A\nL Loop/A Loop/B\n");
  const auto data = systemZoneData({.root = scratch.path()}, "Loop/A");
  REQUIRE_FALSE(data.has_value());
  CHECK(is(data.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE(
    "system zone data does not follow a tzdata.zi link to an invalid name")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "etc/passwd", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "tzdata.zi",
            "L ../../../etc/passwd Evil/Zone\n");
  const auto data = systemZoneData({.root = scratch.path()}, "Evil/Zone");
  REQUIRE_FALSE(data.has_value());
  CHECK(is(data.error(), UNKNOWN_TIME_ZONE));
  const auto zoneinfo = scratch.path() / ZONEINFO;
  writeFile(zoneinfo / "Europe/FifteenLetters1", LONDON_DATA);
  writeFile(zoneinfo / "Europe/Lon~don", LONDON_DATA);
  writeFile(zoneinfo / "tzdata.zi", "L Europe/FifteenLetters1 Evil/Long\n"
                                    "L Europe/Lon~don Evil/Tilde\n");
  for (const auto alias :
       {std::string_view{"Evil/Long"}, std::string_view{"Evil/Tilde"}}) {
    const auto invalid = systemZoneData({.root = scratch.path()}, alias);
    REQUIRE_FALSE(invalid.has_value());
    CHECK(is(invalid.error(), UNKNOWN_TIME_ZONE));
  }
}

TEST_CASE(
    "system zone data treats a missing or unreadable tzdata.zi as no link")
{
  const auto scratch = ScratchDirectory{};
  const auto zoneinfo = scratch.path() / ZONEINFO;
  writeFile(zoneinfo / "Europe/London", LONDON_DATA);
  const auto absent = systemZoneData({.root = scratch.path()}, "GB");
  REQUIRE_FALSE(absent.has_value());
  CHECK(is(absent.error(), UNKNOWN_TIME_ZONE));
  auto error = std::error_code{};
  std::filesystem::create_directories(zoneinfo / "tzdata.zi", error);
  const auto unreadable = systemZoneData({.root = scratch.path()}, "GB");
  REQUIRE_FALSE(unreadable.has_value());
  CHECK(is(unreadable.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("system zone data follows at most eight tzdata.zi links")
{
  const auto scratch = ScratchDirectory{};
  const auto zoneinfo = scratch.path() / ZONEINFO;
  writeFile(zoneinfo / "Europe/London", LONDON_DATA);
  auto links = std::string{"L Europe/London Hop/1\n"};
  for (int hop = 1; hop < 9; ++hop) {
    links += "L Hop/" + std::to_string(hop) + " Hop/" +
             std::to_string(hop + 1) + "\n";
  }
  writeFile(zoneinfo / "tzdata.zi", links);
  const auto eighth = systemZoneData({.root = scratch.path()}, "Hop/8");
  REQUIRE(eighth.has_value());
  CHECK(*eighth == toBytes(LONDON_DATA));
  const auto ninth = systemZoneData({.root = scratch.path()}, "Hop/9");
  REQUIRE_FALSE(ninth.has_value());
  CHECK(is(ninth.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("TZ names a zone file in the zoneinfo tree by its name")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  const auto zone = currentSystemZone(
      {.root = scratch.path(), .tz = std::string{"Europe/London"}});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::byName);
  CHECK(zone->name == "Europe/London");
}

TEST_CASE("TZ prefers a zone file over a POSIX rule with the same spelling")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "EST5EDT", LONDON_DATA);
  const auto zone =
      currentSystemZone({.root = scratch.path(), .tz = std::string{"EST5EDT"}});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::byName);
  CHECK(zone->name == "EST5EDT");
}

TEST_CASE("TZ takes a POSIX rule when no zone file has its spelling")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  for (const auto& rule :
       {std::string{"UTC+3"}, std::string{"EST5EDT,M3.2.0,M11.1.0"},
        std::string{"<+0330>-3:30"}}) {
    const auto zone = currentSystemZone({.root = scratch.path(), .tz = rule});
    REQUIRE(zone.has_value());
    CHECK(zone->form == SystemZoneForm::rule);
    CHECK(zone->name == rule);
    CHECK(zone->rule == rule);
  }
}

TEST_CASE("TZ takes a POSIX rule when the zoneinfo directory is missing")
{
  const auto scratch = ScratchDirectory{};
  const auto zone =
      currentSystemZone({.root = scratch.path(), .tz = std::string{"UTC+3"}});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::rule);
}

TEST_CASE("TZ reports a name that is neither a file nor a rule as unknown")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Europe/London", LONDON_DATA);
  const auto zone = currentSystemZone(
      {.root = scratch.path(), .tz = std::string{"Mars/Olympus_Mons"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), UNKNOWN_TIME_ZONE));
}

TEST_CASE("TZ reports a zone name with no zoneinfo directory as unavailable")
{
  const auto scratch = ScratchDirectory{};
  const auto zone = currentSystemZone(
      {.root = scratch.path(), .tz = std::string{"Europe/London"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("TZ path reads the TZif file it names as the zone's bytes")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Tokyo", TOKYO_DATA);
  const auto zone =
      currentSystemZone({.root = scratch.path(),
                         .tz = std::string{"/usr/share/zoneinfo/Asia/Tokyo"}});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::tzif);
  CHECK(zone->name == "Asia/Tokyo");
  CHECK(zone->tzif == toBytes(TOKYO_DATA));
}

TEST_CASE("TZ path names a file outside zoneinfo by the path itself")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "opt/tz/custom", TOKYO_DATA);
  const auto zone = currentSystemZone(
      {.root = scratch.path(), .tz = std::string{"/opt/tz/custom"}});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::tzif);
  CHECK(zone->name == "/opt/tz/custom");
  CHECK(zone->tzif == toBytes(TOKYO_DATA));
}

TEST_CASE("TZ path with a leading colon names the same file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Tokyo", TOKYO_DATA);
  const auto zone =
      currentSystemZone({.root = scratch.path(),
                         .tz = std::string{":/usr/share/zoneinfo/Asia/Tokyo"}});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Asia/Tokyo");
  CHECK(zone->tzif == toBytes(TOKYO_DATA));
}

TEST_CASE("TZ path to a missing file or a directory is unavailable")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Tokyo", TOKYO_DATA);
  for (const auto& path :
       {std::string{"/nonexistent/zone"}, std::string{"/usr/share/zoneinfo"}}) {
    const auto zone = currentSystemZone({.root = scratch.path(), .tz = path});
    REQUIRE_FALSE(zone.has_value());
    CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
  }
}

TEST_CASE("TZ path accepts a file of exactly one mebibyte")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "opt/big", std::string(MAX_TZIF_FILE_SIZE, 'x'));
  const auto zone = currentSystemZone(
      {.root = scratch.path(), .tz = std::string{"/opt/big"}});
  REQUIRE(zone.has_value());
  CHECK(zone->tzif.size() == MAX_TZIF_FILE_SIZE);
}

TEST_CASE("TZ path rejects a file over one mebibyte as invalid TZif")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "opt/big",
            std::string(MAX_TZIF_FILE_SIZE + 1, 'x'));
  const auto zone = currentSystemZone(
      {.root = scratch.path(), .tz = std::string{"/opt/big"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), INVALID_TZIF));
  CHECK(zone.error().detail == "/opt/big");
}

TEST_CASE("TZ path naming a character device is unavailable as zone data")
{
  const auto zone = currentSystemZone({.tz = std::string{"/dev/null"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
  CHECK(zone.error().detail == "/dev/null");
}

TEST_CASE("localtime symbolic link names its zone and is read by name")
{
  const auto scratch = ScratchDirectory{};
  linkLocaltime(scratch.path(), "/usr/share/zoneinfo/Europe/Madrid");
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::byName);
  CHECK(zone->name == "Europe/Madrid");
}

TEST_CASE("localtime link to a regular file outside zoneinfo reads that file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "opt/tz/custom", TOKYO_DATA);
  linkLocaltime(scratch.path(), "../opt/tz/custom");
  const auto name = currentZoneNameIn({.root = scratch.path()});
  REQUIRE_FALSE(name.has_value());
  CHECK(is(name.error(), LOCALTIME_IS_FILE));
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::tzif);
  CHECK(zone->name == "/etc/localtime");
  CHECK(zone->tzif == toBytes(TOKYO_DATA));
}

TEST_CASE(
    "localtime regular file gives its own bytes and the name /etc/localtime "
    "when no zone file matches")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::tzif);
  CHECK(zone->name == "/etc/localtime");
  CHECK(zone->tzif == toBytes(TOKYO_DATA));
}

TEST_CASE("localtime regular file takes the name of a byte-identical zone file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Tokyo", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "Asia/Seoul", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Asia/Tokyo");
  CHECK(zone->tzif == toBytes(TOKYO_DATA));
}

TEST_CASE("localtime regular file skips identical copies under posix, right, "
          "Factory, posixrules and localtime")
{
  const auto scratch = ScratchDirectory{};
  for (const auto& copy : {"posix/Asia/Tokyo", "right/Asia/Tokyo", "Factory",
                           "posixrules", "localtime"}) {
    writeFile(scratch.path() / ZONEINFO / copy, TOKYO_DATA);
  }
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "/etc/localtime");
}

TEST_CASE("localtime regular file takes the first identical zone in name order")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Zone/B", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "Zone/A", TOKYO_DATA);
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Zone/A");
}

TEST_CASE("localtime regular file names a link alias by its canonical target")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Calcutta", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "Asia/Kolkata", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "tzdata.zi",
            "L Asia/Kolkata Asia/Calcutta\n");
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Asia/Kolkata");
}

TEST_CASE("localtime regular file keeps the matched alias without tzdata.zi")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Asia/Calcutta", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "Asia/Kolkata", TOKYO_DATA);
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Asia/Calcutta");
}

TEST_CASE("localtime regular file skips an identical file whose name is not a "
          "valid zone name")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Zone/Bad Name", TOKYO_DATA);
  writeFile(scratch.path() / ZONEINFO / "Zone/Good", TOKYO_DATA);
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Zone/Good");
}

TEST_CASE("localtime regular file searches the TZDIR directory when it is set")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "alternate/Asia/Tokyo", TOKYO_DATA);
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto environment =
      ZoneEnvironment{.root = scratch.path(),
                      .tzdir = (scratch.path() / "alternate").string()};
  const auto zone = currentSystemZone(environment);
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Asia/Tokyo");
}

TEST_CASE("localtime regular file over one mebibyte is invalid TZif")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "etc/localtime",
            std::string(MAX_TZIF_FILE_SIZE + 1, 'x'));
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), INVALID_TZIF));
  CHECK(zone.error().detail == "/etc/localtime");
}

TEST_CASE("TZ takes precedence over a localtime regular file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone =
      currentSystemZone({.root = scratch.path(), .tz = std::string{"UTC+3"}});
  REQUIRE(zone.has_value());
  CHECK(zone->form == SystemZoneForm::rule);
}

TEST_CASE("readZoneFile reads a file of exactly the cap")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "exact", std::string(MAX_TZIF_FILE_SIZE, 'x'));
  const auto bytes = readZoneFile(scratch.path() / "exact");
  REQUIRE(bytes.has_value());
  CHECK(bytes->size() == MAX_TZIF_FILE_SIZE);
}

TEST_CASE("readZoneFile rejects a file one byte over the cap as invalid TZif")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "over", std::string(MAX_TZIF_FILE_SIZE + 1, 'x'));
  const auto bytes = readZoneFile(scratch.path() / "over");
  REQUIRE_FALSE(bytes.has_value());
  CHECK(is(bytes.error(), INVALID_TZIF));
}

TEST_CASE(
    "TZ naming a procfs file reads at most the cap and fails as invalid TZif")
{
  const auto zone =
      currentSystemZone({.tz = std::string{"/proc/self/pagemap"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), INVALID_TZIF));
}

TEST_CASE("localtime search names a zone found within the entry limit")
{
  const auto scratch = ScratchDirectory{};
  for (auto index = std::size_t{0}; index + 1 < MAX_SEARCH_ENTRIES; ++index) {
    writeFile(scratch.path() / ZONEINFO / ("A" + std::to_string(index)), "x");
  }
  writeFile(scratch.path() / ZONEINFO / "Zulu", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Zulu");
}

TEST_CASE(
    "localtime search falls back to the localtime name past the entry limit")
{
  const auto scratch = ScratchDirectory{};
  for (auto index = std::size_t{0}; index <= MAX_SEARCH_ENTRIES; ++index) {
    writeFile(scratch.path() / ZONEINFO / ("A" + std::to_string(index)), "x");
  }
  writeFile(scratch.path() / ZONEINFO / "Zulu", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "/etc/localtime");
}

TEST_CASE("localtime search falls back one entry past the limit")
{
  const auto scratch = ScratchDirectory{};
  for (auto index = std::size_t{0}; index < MAX_SEARCH_ENTRIES; ++index) {
    writeFile(scratch.path() / ZONEINFO / ("A" + std::to_string(index)), "x");
  }
  writeFile(scratch.path() / ZONEINFO / "Zulu", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "/etc/localtime");
}

TEST_CASE("localtime search counts nested entries against one shared limit")
{
  const auto scratch = ScratchDirectory{};
  for (auto index = std::size_t{0}; index + 1 < MAX_SEARCH_ENTRIES; ++index) {
    writeFile(scratch.path() / ZONEINFO / NESTED_ZONE_DIRECTORY /
                  ("A" + std::to_string(index)),
              "x");
  }
  writeFile(scratch.path() / ZONEINFO / "Zulu", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "/etc/localtime");
}

TEST_CASE("localtime search finds a zone when nested entries fill the limit")
{
  const auto scratch = ScratchDirectory{};
  for (auto index = std::size_t{0}; index + 2 < MAX_SEARCH_ENTRIES; ++index) {
    writeFile(scratch.path() / ZONEINFO / NESTED_ZONE_DIRECTORY /
                  ("A" + std::to_string(index)),
              "x");
  }
  writeFile(scratch.path() / ZONEINFO / "Zulu", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Zulu");
}

TEST_CASE("a localtime file is named after at most eight tzdata.zi link hops")
{
  const auto scratch = ScratchDirectory{};
  auto links = std::string{};
  for (auto hop = 1; hop <= 9; ++hop) {
    links += "L Chain/H" + std::to_string(hop - 1) + " Chain/H" +
             std::to_string(hop) + "\n";
  }
  writeFile(scratch.path() / ZONEINFO / "tzdata.zi", links);
  writeFile(scratch.path() / ZONEINFO / "Chain/H9", LONDON_DATA);
  writeFile(scratch.path() / "etc/localtime", LONDON_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Chain/H1");
}

TEST_CASE("localtime regular file skips a same-size zone file with other bytes")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / ZONEINFO / "Africa/Abidjan", "TZif2 Tokyx");
  writeFile(scratch.path() / ZONEINFO / "Asia/Tokyo", TOKYO_DATA);
  writeFile(scratch.path() / "etc/localtime", TOKYO_DATA);
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE(zone.has_value());
  CHECK(zone->name == "Asia/Tokyo");
}

TEST_CASE("system zone is unavailable when /etc/localtime is missing")
{
  const auto scratch = ScratchDirectory{};
  const auto zone = currentSystemZone({.root = scratch.path()});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
}

TEST_CASE("a zone file the operating system refuses to read is unavailable")
{
  const auto zone = currentSystemZone({.tz = std::string{"/proc/self/mem"}});
  REQUIRE_FALSE(zone.has_value());
  CHECK(is(zone.error(), TZDATA_UNAVAILABLE));
}
