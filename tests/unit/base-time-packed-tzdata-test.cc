#include "base/time/packed-tzdata.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tz-bytes.hxx>
#include <vector>

namespace
{
using nacar::tz_detail::findZone;
using nacar::tz_detail::parsePackedTzdata;
using nacar::tz_fixture::encodePacked;
using nacar::tz_fixture::Integer;
using nacar::tz_fixture::PackedEntry;
using nacar::tz_fixture::PackedSpec;
using nacar::tz_fixture::Patch;

constexpr std::size_t INDEX_OFFSET_FIELD = 12;
constexpr std::size_t DATA_OFFSET_FIELD = 16;
constexpr std::size_t FIRST_ENTRY = 24;
constexpr std::size_t FIRST_START = FIRST_ENTRY + 40;
constexpr std::size_t FIRST_LENGTH = FIRST_ENTRY + 44;
constexpr std::size_t FIRST_UNUSED = FIRST_ENTRY + 48;
constexpr std::uint32_t FOUR_ZONES_DATA = 24 + 4 * 52;

std::vector<std::uint8_t> fourZones()
{
  auto spec = PackedSpec{};
  spec.entries = {PackedEntry{.name = "America/New_York", .blob = {1, 2, 3}},
                  PackedEntry{.name = "Asia/Tokyo", .blob = {4, 5}},
                  PackedEntry{.name = "Europe/London", .blob = {6, 7, 8, 9}},
                  PackedEntry{.name = "Pacific/Auckland", .blob = {10}}};
  return encodePacked(spec);
}

std::vector<std::uint8_t> withPatch(std::vector<std::uint8_t> bytes,
                                    const Patch& change)
{
  nacar::tz_fixture::patch(bytes, change);
  return bytes;
}

Patch byteAt(std::size_t offset, std::uint8_t value)
{
  return Patch{.offset = offset,
               .integer = Integer{.value = value, .width = 1}};
}

Patch wordAt(std::size_t offset, std::uint32_t value)
{
  return Patch{.offset = offset, .integer = nacar::tz_fixture::u32(value)};
}

bool rejects(const std::vector<std::uint8_t>& bytes)
{
  const auto result = parsePackedTzdata(bytes);
  return !result &&
         nacar::is(result.error(), nacar::time_errors::INVALID_PACKED_TZDATA);
}

std::span<const std::uint8_t> blobOf(const std::vector<std::uint8_t>& bytes,
                                     std::string_view name)
{
  const auto tzdata = parsePackedTzdata(bytes);
  REQUIRE(tzdata.has_value());
  const auto blob = findZone(*tzdata, name);
  REQUIRE(blob.has_value());
  return blob.value_or(std::span<const std::uint8_t>{});
}
}

TEST_CASE("parsePackedTzdata lists the zones of a packed file in name order")
{
  const auto tzdata = parsePackedTzdata(fourZones());

  REQUIRE(tzdata.has_value());
  REQUIRE(tzdata->zones.size() == 4);
  CHECK(tzdata->zones[0].name == "America/New_York");
  CHECK(tzdata->zones[3].name == "Pacific/Auckland");
  CHECK(tzdata->zones[3].length == 1);
}

TEST_CASE("findZone returns the data of the named zone")
{
  const auto bytes = fourZones();

  const auto london = blobOf(bytes, "Europe/London");
  CHECK(std::vector<std::uint8_t>(london.begin(), london.end()) ==
        std::vector<std::uint8_t>{6, 7, 8, 9});
  const auto newYork = blobOf(bytes, "America/New_York");
  CHECK(std::vector<std::uint8_t>(newYork.begin(), newYork.end()) ==
        std::vector<std::uint8_t>{1, 2, 3});
  const auto auckland = blobOf(bytes, "Pacific/Auckland");
  CHECK(std::vector<std::uint8_t>(auckland.begin(), auckland.end()) ==
        std::vector<std::uint8_t>{10});
}

TEST_CASE(
    "findZone returns nothing for a missing, partial or differently cased name")
{
  const auto tzdata = parsePackedTzdata(fourZones());
  REQUIRE(tzdata.has_value());

  for (const auto* name : {"", "Europe", "Europe/Paris", "Europe/London/",
                           "Europe/Londo", "europe/london", "Zulu",
                           "America/New_York2", "Aaa", "Pacific/Auckland "}) {
    CAPTURE(name);
    CHECK_FALSE(findZone(*tzdata, name).has_value());
  }
}

TEST_CASE("findZone finds the first and the last entry of the index")
{
  auto spec = PackedSpec{};
  spec.entries = {PackedEntry{.name = "A", .blob = {1}},
                  PackedEntry{.name = "B", .blob = {2}},
                  PackedEntry{.name = "C", .blob = {3}}};
  const auto tzdata = parsePackedTzdata(encodePacked(spec));
  REQUIRE(tzdata.has_value());

  CHECK(findZone(*tzdata, "A").has_value());
  CHECK(findZone(*tzdata, "C").has_value());
  CHECK_FALSE(findZone(*tzdata, "0").has_value());
  CHECK_FALSE(findZone(*tzdata, "D").has_value());
}

TEST_CASE("parsePackedTzdata accepts a file without zones")
{
  const auto bytes = encodePacked(PackedSpec{});
  const auto tzdata = parsePackedTzdata(bytes);

  REQUIRE(tzdata.has_value());
  CHECK(tzdata->zones.empty());
  CHECK_FALSE(findZone(*tzdata, "Europe/London").has_value());
}

TEST_CASE("parsePackedTzdata accepts a 40 character name without a terminator")
{
  const auto name = std::string(40, 'z');
  auto spec = PackedSpec{};
  spec.entries = {PackedEntry{.name = name, .blob = {9}}};
  const auto tzdata = parsePackedTzdata(encodePacked(spec));

  REQUIRE(tzdata.has_value());
  CHECK(findZone(*tzdata, name).has_value());
  CHECK_FALSE(findZone(*tzdata, name + "z").has_value());
}

TEST_CASE("findZone stops the name at the first NUL byte of an index entry")
{
  auto spec = PackedSpec{};
  spec.entries = {PackedEntry{.name = "Zone", .blob = {1}}};
  auto bytes = encodePacked(spec);
  bytes[FIRST_ENTRY + 5] = 'x';

  const auto tzdata = parsePackedTzdata(bytes);
  REQUIRE(tzdata.has_value());
  CHECK(findZone(*tzdata, "Zone").has_value());
  CHECK_FALSE(findZone(*tzdata, "Zonex").has_value());
}

TEST_CASE("parsePackedTzdata ignores the unused field of an index entry")
{
  CHECK(parsePackedTzdata(withPatch(fourZones(), wordAt(FIRST_UNUSED, 7)))
            .has_value());
}

TEST_CASE("parsePackedTzdata rejects a file shorter than its header")
{
  CHECK(rejects(std::vector<std::uint8_t>(23, 0)));
  CHECK(rejects(std::vector<std::uint8_t>{}));
}

TEST_CASE("parsePackedTzdata rejects every truncation of a valid file")
{
  const auto bytes = fourZones();

  for (auto length = std::size_t{0}; length < bytes.size(); ++length) {
    auto truncated = bytes;
    truncated.resize(length);
    CAPTURE(length);
    CHECK(rejects(truncated));
  }
}

TEST_CASE("parsePackedTzdata rejects a version string that is not tzdata")
{
  CHECK(rejects(withPatch(fourZones(), byteAt(0, 'X'))));
}

TEST_CASE("parsePackedTzdata rejects a version string without a terminator in "
          "byte 11")
{
  CHECK(rejects(withPatch(fourZones(), byteAt(11, 'x'))));
}

TEST_CASE("parsePackedTzdata rejects offsets out of order or past the file")
{
  const auto bytes = fourZones();
  const auto size = static_cast<std::uint32_t>(bytes.size());

  CHECK(rejects(withPatch(bytes, wordAt(INDEX_OFFSET_FIELD, 0))));
  CHECK(rejects(withPatch(bytes, wordAt(INDEX_OFFSET_FIELD, 23))));
  CHECK(rejects(withPatch(bytes, wordAt(INDEX_OFFSET_FIELD, 0xFFFFFFFF))));
  CHECK(rejects(withPatch(bytes, wordAt(INDEX_OFFSET_FIELD, size))));
  CHECK(rejects(withPatch(bytes, wordAt(DATA_OFFSET_FIELD, size + 1))));
  CHECK(rejects(withPatch(bytes, wordAt(DATA_OFFSET_FIELD, 0xFFFFFFFF))));
  CHECK(rejects(withPatch(withPatch(bytes, wordAt(INDEX_OFFSET_FIELD, 40)),
                          wordAt(DATA_OFFSET_FIELD, 24))));
  const auto empty = encodePacked(PackedSpec{});
  CHECK(rejects(withPatch(withPatch(empty, wordAt(INDEX_OFFSET_FIELD, 25)),
                          wordAt(DATA_OFFSET_FIELD, 25))));
  CHECK(rejects(withPatch(withPatch(empty, wordAt(INDEX_OFFSET_FIELD, 23)),
                          wordAt(DATA_OFFSET_FIELD, 23))));
}

TEST_CASE("parsePackedTzdata rejects an index whose size is not a whole number "
          "of entries")
{
  const auto bytes = fourZones();

  CHECK(rejects(
      withPatch(bytes, wordAt(DATA_OFFSET_FIELD, FOUR_ZONES_DATA - 1))));
  CHECK(rejects(
      withPatch(bytes, wordAt(DATA_OFFSET_FIELD, FOUR_ZONES_DATA + 1))));
}

TEST_CASE("parsePackedTzdata rejects an index entry with an empty name")
{
  CHECK(rejects(withPatch(fourZones(), byteAt(FIRST_ENTRY, 0))));
}

TEST_CASE("parsePackedTzdata rejects names that are not strictly ascending")
{
  auto unsorted = PackedSpec{};
  unsorted.entries = {PackedEntry{.name = "Europe/London", .blob = {1}},
                      PackedEntry{.name = "America/New_York", .blob = {2}}};
  CHECK(rejects(encodePacked(unsorted)));

  auto duplicated = PackedSpec{};
  duplicated.entries = {PackedEntry{.name = "Asia/Tokyo", .blob = {1}},
                        PackedEntry{.name = "Asia/Tokyo", .blob = {2}}};
  CHECK(rejects(encodePacked(duplicated)));
}

TEST_CASE(
    "parsePackedTzdata rejects zone data that starts or ends outside the file")
{
  const auto bytes = fourZones();
  const auto size = static_cast<std::uint32_t>(bytes.size());

  CHECK(rejects(withPatch(bytes, wordAt(FIRST_START, 0xFFFFFFFF))));
  CHECK(rejects(withPatch(bytes, wordAt(FIRST_LENGTH, 0xFFFFFFFF))));
  CHECK(rejects(withPatch(bytes, wordAt(FIRST_LENGTH, size))));
}
