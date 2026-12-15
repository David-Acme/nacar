#include "base/time/packed-tzdata.hxx"

#include "base/time/binary-reader.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::tz_detail
{
namespace
{
using Bytes = std::span<const std::uint8_t>;

constexpr std::size_t HEADER_SIZE = 24;
constexpr std::size_t VERSION_SIZE = 12;
constexpr std::size_t INDEX_OFFSET_FIELD = 12;
constexpr std::size_t DATA_OFFSET_FIELD = 16;
constexpr std::size_t NAME_SIZE = 40;
constexpr std::size_t INDEX_ENTRY_SIZE = 52;
constexpr std::size_t START_FIELD = 40;
constexpr std::size_t LENGTH_FIELD = 44;
constexpr std::string_view VERSION_PREFIX = "tzdata";

bool hasVersionPrefix(Bytes bytes)
{
  return std::ranges::equal(bytes.first(VERSION_PREFIX.size()), VERSION_PREFIX,
                            [](std::uint8_t value, char expected) {
                              return static_cast<char>(value) == expected;
                            });
}

std::string nameAt(Bytes bytes, std::size_t entry)
{
  auto name = std::string{};
  for (auto index = std::size_t{0};
       index < NAME_SIZE && bytes[entry + index] != 0; ++index) {
    name.push_back(static_cast<char>(bytes[entry + index]));
  }
  return name;
}
}

Result<PackedTzdata> parsePackedTzdata(std::span<const std::uint8_t> bytes)
{
  if (bytes.size() < HEADER_SIZE || !hasVersionPrefix(bytes) ||
      bytes[VERSION_SIZE - 1] != 0) {
    return fail(time_errors::INVALID_PACKED_TZDATA,
                "packed time zone header is missing or has a bad version");
  }
  const auto indexOffset = std::size_t{readU32(bytes, INDEX_OFFSET_FIELD)};
  const auto dataOffset = std::size_t{readU32(bytes, DATA_OFFSET_FIELD)};
  if (indexOffset < HEADER_SIZE || indexOffset > dataOffset ||
      dataOffset > bytes.size()) {
    return fail(time_errors::INVALID_PACKED_TZDATA,
                "packed time zone offsets are out of order or past the file");
  }
  if ((dataOffset - indexOffset) % INDEX_ENTRY_SIZE != 0) {
    return fail(time_errors::INVALID_PACKED_TZDATA,
                "packed time zone index size is not a multiple of 52");
  }
  auto tzdata = PackedTzdata{.bytes = bytes, .zones = {}};
  tzdata.zones.reserve((dataOffset - indexOffset) / INDEX_ENTRY_SIZE);
  for (auto entry = indexOffset; entry < dataOffset;
       entry += INDEX_ENTRY_SIZE) {
    auto name = nameAt(bytes, entry);
    if (name.empty()) {
      return fail(time_errors::INVALID_PACKED_TZDATA,
                  "packed time zone index entry has an empty name");
    }
    if (!tzdata.zones.empty() && name <= tzdata.zones.back().name) {
      return fail(time_errors::INVALID_PACKED_TZDATA,
                  "packed time zone names are not strictly ascending");
    }
    const auto start = std::uint64_t{readU32(bytes, entry + START_FIELD)};
    const auto length = std::uint64_t{readU32(bytes, entry + LENGTH_FIELD)};
    if (std::uint64_t{dataOffset} + start + length > bytes.size()) {
      return fail(time_errors::INVALID_PACKED_TZDATA,
                  "packed time zone data lies outside the file");
    }
    tzdata.zones.push_back(
        PackedZone{.name = std::move(name),
                   .offset = dataOffset + static_cast<std::size_t>(start),
                   .length = static_cast<std::size_t>(length)});
  }
  return tzdata;
}

std::optional<std::span<const std::uint8_t>>
findZone(const PackedTzdata& tzdata, std::string_view name)
{
  const auto position =
      std::ranges::lower_bound(tzdata.zones, name, {}, &PackedZone::name);
  if (position == tzdata.zones.end() || position->name != name) {
    return std::nullopt;
  }
  return tzdata.bytes.subspan(position->offset, position->length);
}
}
