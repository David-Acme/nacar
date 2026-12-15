#include "base/time/packed-tzdata.hxx"
#include "scratch-directory.hxx"
#include "tzpack/pack-errors.hxx"
#include "tzpack/tzpack.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace
{
using nacar::is;
using nacar::pack_errors::EMPTY_TREE;
using nacar::pack_errors::INVALID_VERSION;
using nacar::pack_errors::INVALID_ZONE_FILE;
using nacar::pack_errors::INVALID_ZONE_NAME;
using nacar::pack_errors::LINK_OUTSIDE_TREE;
using nacar::pack_errors::TOO_LARGE;
using nacar::pack_errors::UNREADABLE_FILE;
using nacar::pack_errors::UNREADABLE_TREE;
using nacar::test_support::RestoredPermissions;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::toBytes;
using nacar::test_support::writeFile;
using nacar::tz_detail::findZone;
using nacar::tz_detail::parsePackedTzdata;
using nacar::tzpack::checkedPackedSize;
using nacar::tzpack::packZoneTree;

constexpr std::string_view VERSION = "2026f";
constexpr std::string_view LONDON = "TZif2 London rules";
constexpr std::uint64_t MAX_PACKED_SIZE = 0xFFFFFFFFU;
constexpr std::string_view NEW_YORK = "TZif2 New York rules";
constexpr std::size_t HEADER_SIZE = 24;
constexpr std::size_t INDEX_ENTRY_SIZE = 52;
constexpr std::size_t VERSION_FIELD_SIZE = 12;
constexpr std::size_t BYTE_BITS = 8;

std::vector<std::uint8_t> bytesOf(std::span<const std::uint8_t> bytes)
{
  return {bytes.begin(), bytes.end()};
}

std::uint32_t bigEndianAt(const std::vector<std::uint8_t>& bytes,
                          std::size_t offset)
{
  auto value = std::uint32_t{0};
  for (auto index = std::size_t{0}; index < 4; ++index) {
    value = (value << BYTE_BITS) | std::uint32_t{bytes[offset + index]};
  }
  return value;
}

void writeZoneTree(const std::filesystem::path& root)
{
  writeFile(root / "Europe/London", LONDON);
  writeFile(root / "America/New_York", NEW_YORK);
  writeFile(root / "US/Eastern", NEW_YORK);
}
}

TEST_CASE("packed tzdata round trips every zone through the packed reader")
{
  const auto scratch = ScratchDirectory{};
  writeZoneTree(scratch.path());
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE(packed.has_value());
  const auto tzdata = parsePackedTzdata(*packed);
  REQUIRE(tzdata.has_value());
  CHECK(tzdata->zones.size() == 3);
  const auto london = findZone(*tzdata, "Europe/London");
  REQUIRE(london.has_value());
  CHECK(bytesOf(london.value_or(std::span<const std::uint8_t>{})) ==
        toBytes(LONDON));
  const auto eastern = findZone(*tzdata, "US/Eastern");
  REQUIRE(eastern.has_value());
  CHECK(bytesOf(eastern.value_or(std::span<const std::uint8_t>{})) ==
        toBytes(NEW_YORK));
  CHECK_FALSE(findZone(*tzdata, "Europe/Paris").has_value());
}

TEST_CASE("packed tzdata header records the version and the offsets")
{
  const auto scratch = ScratchDirectory{};
  writeZoneTree(scratch.path());
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE(packed.has_value());
  const auto& bytes = *packed;
  auto version = toBytes("tzdata2026f");
  version.resize(VERSION_FIELD_SIZE, 0);
  CHECK(std::vector<std::uint8_t>(bytes.begin(),
                                  bytes.begin() + VERSION_FIELD_SIZE) ==
        version);
  CHECK(bigEndianAt(bytes, 12) == HEADER_SIZE);
  CHECK(bigEndianAt(bytes, 16) == HEADER_SIZE + 3 * INDEX_ENTRY_SIZE);
  CHECK(bigEndianAt(bytes, 20) == bytes.size());
}

TEST_CASE("packed tzdata stores identical zone contents once")
{
  const auto scratch = ScratchDirectory{};
  writeZoneTree(scratch.path());
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE(packed.has_value());
  CHECK(packed->size() ==
        HEADER_SIZE + 3 * INDEX_ENTRY_SIZE + LONDON.size() + NEW_YORK.size());
}

TEST_CASE("an empty zone tree is rejected")
{
  const auto scratch = ScratchDirectory{};
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), EMPTY_TREE));
}

TEST_CASE("a file without the TZif magic is rejected")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Europe/London", "NOPE rules");
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), INVALID_ZONE_FILE));
}

TEST_CASE("a zone file shorter than the TZif magic is rejected")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Europe/London", "TZ");
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), INVALID_ZONE_FILE));
}

TEST_CASE("a file whose path is not a valid zone name is rejected")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Europe/Bad Name", LONDON);
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), INVALID_ZONE_NAME));
}

TEST_CASE("a version that does not fit the header field is rejected")
{
  const auto scratch = ScratchDirectory{};
  writeZoneTree(scratch.path());
  for (const auto version :
       {std::string_view{""}, std::string_view{"2026F"},
        std::string_view{"123456"}, std::string_view{"20 26"},
        std::string_view{"2026-f"}}) {
    const auto packed = packZoneTree(scratch.path(), version);
    REQUIRE_FALSE(packed.has_value());
    CHECK(is(packed.error(), INVALID_VERSION));
  }
}

TEST_CASE("a version with a character after z is rejected")
{
  const auto scratch = ScratchDirectory{};
  writeZoneTree(scratch.path());
  for (const auto version :
       {std::string_view{"2026{"}, std::string_view{"2026~"}}) {
    const auto packed = packZoneTree(scratch.path(), version);
    REQUIRE_FALSE(packed.has_value());
    CHECK(is(packed.error(), INVALID_VERSION));
  }
}

TEST_CASE("a zone tree that does not exist is reported")
{
  const auto scratch = ScratchDirectory{};
  const auto packed = packZoneTree(scratch.path() / "missing", VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), UNREADABLE_TREE));
}

TEST_CASE("packed sizes above the 32-bit header fields are rejected")
{
  const auto largest = checkedPackedSize(MAX_PACKED_SIZE);
  REQUIRE(largest.has_value());
  CHECK(*largest == MAX_PACKED_SIZE);
  const auto tooLarge = checkedPackedSize(MAX_PACKED_SIZE + 1);
  REQUIRE_FALSE(tooLarge.has_value());
  CHECK(is(tooLarge.error(), TOO_LARGE));
}

TEST_CASE("an unreadable zone file is reported")
{
  const auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "Europe/London";
  writeFile(file, LONDON);
  const auto restore = RestoredPermissions{file};
  std::filesystem::permissions(file, std::filesystem::perms::none);
  if (std::ifstream{file}.is_open()) {
    SKIP("the process can still read a file without read permission");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), UNREADABLE_FILE));
}

TEST_CASE("a zone file the process cannot stat is reported as unreadable")
{
  const auto scratch = ScratchDirectory{};
  const auto locked = scratch.path() / "Locked";
  writeFile(locked / "Zone", LONDON);
  const auto restore = RestoredPermissions{locked};
  std::filesystem::permissions(locked, std::filesystem::perms::owner_read);
  auto error = std::error_code{};
  static_cast<void>(std::filesystem::status(locked / "Zone", error));
  if (!error) {
    SKIP("the process can still search a directory without search permission");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), UNREADABLE_FILE));
}

TEST_CASE("an unreadable directory in the zone tree is reported")
{
  const auto scratch = ScratchDirectory{};
  const auto hidden = scratch.path() / "Hidden";
  writeFile(hidden / "Zone", LONDON);
  const auto restore = RestoredPermissions{hidden};
  std::filesystem::permissions(hidden, std::filesystem::perms::none);
  auto error = std::error_code{};
  const auto listing = std::filesystem::directory_iterator{hidden, error};
  if (!error) {
    SKIP("the process can still list a directory without read permission");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), UNREADABLE_TREE));
}

TEST_CASE("a zone link inside the tree packs under its own name too")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Europe/London", LONDON);
  std::filesystem::create_directories(scratch.path() / "US");
  auto error = std::error_code{};
  std::filesystem::create_symlink("../Europe/London",
                                  scratch.path() / "US/Eastern", error);
  if (error) {
    SKIP("the process cannot create symbolic links");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE(packed.has_value());
  const auto tzdata = parsePackedTzdata(*packed);
  REQUIRE(tzdata.has_value());
  CHECK(tzdata->zones.size() == 2);
  const auto eastern = findZone(*tzdata, "US/Eastern");
  REQUIRE(eastern.has_value());
  CHECK(bytesOf(eastern.value_or(std::span<const std::uint8_t>{})) ==
        toBytes(LONDON));
  CHECK(packed->size() == HEADER_SIZE + 2 * INDEX_ENTRY_SIZE + LONDON.size());
}

TEST_CASE("a zone link that points outside the tree is rejected by name")
{
  const auto scratch = ScratchDirectory{};
  const auto outside = ScratchDirectory{};
  writeFile(outside.path() / "London", LONDON);
  writeFile(scratch.path() / "Europe/London", LONDON);
  std::filesystem::create_directories(scratch.path() / "US");
  auto error = std::error_code{};
  std::filesystem::create_symlink(outside.path() / "London",
                                  scratch.path() / "US/Eastern", error);
  if (error) {
    SKIP("the process cannot create symbolic links");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), LINK_OUTSIDE_TREE));
  CHECK(packed.error().detail == "US/Eastern");
}

TEST_CASE("a dangling zone link is reported as unreadable by name")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Europe/London", LONDON);
  std::filesystem::create_directories(scratch.path() / "US");
  auto error = std::error_code{};
  std::filesystem::create_symlink("../nowhere", scratch.path() / "US/Dangling",
                                  error);
  if (error) {
    SKIP("the process cannot create symbolic links");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), UNREADABLE_FILE));
  CHECK(packed.error().detail == "US/Dangling");
}

TEST_CASE("a zone link to a directory is reported as unreadable by name")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Europe/London", LONDON);
  std::filesystem::create_directories(scratch.path() / "US");
  auto error = std::error_code{};
  std::filesystem::create_symlink("../Europe", scratch.path() / "US/Dir",
                                  error);
  if (error) {
    SKIP("the process cannot create symbolic links");
  }
  const auto packed = packZoneTree(scratch.path(), VERSION);
  REQUIRE_FALSE(packed.has_value());
  CHECK(is(packed.error(), UNREADABLE_FILE));
  CHECK(packed.error().detail == "US/Dir");
}

TEST_CASE("a zone tree given with a trailing separator packs the same bytes")
{
  const auto scratch = ScratchDirectory{};
  writeZoneTree(scratch.path());
  const auto plain = packZoneTree(scratch.path(), VERSION);
  const auto withSeparator = packZoneTree(scratch.path() / "", VERSION);
  REQUIRE(plain.has_value());
  REQUIRE(withSeparator.has_value());
  CHECK(*withSeparator == *plain);
}
