#include "tz-bytes.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nacar::tz_fixture
{
namespace
{
constexpr std::size_t BYTE_BITS = 8;
constexpr std::size_t PACKED_HEADER_SIZE = 24;
constexpr std::size_t PACKED_VERSION_SIZE = 12;
constexpr std::size_t PACKED_INDEX_SIZE = 52;
constexpr std::size_t PACKED_NAME_SIZE = 40;
constexpr std::uint8_t NEWLINE = '\n';
constexpr std::uint8_t MAGIC_T = 'T';
constexpr std::uint8_t MAGIC_Z = 'Z';
constexpr std::uint8_t MAGIC_I = 'i';
constexpr std::uint8_t MAGIC_F = 'f';

struct HeaderCounts
{
  std::uint32_t isUtc = 0;
  std::uint32_t isStd = 0;
  std::uint32_t leap = 0;
  std::uint32_t time = 0;
  std::uint32_t type = 0;
  std::uint32_t chars = 0;
};

void appendInteger(std::vector<std::uint8_t>& bytes, const Integer& integer)
{
  for (auto index = std::size_t{0}; index < integer.width; ++index) {
    const auto shift = (integer.width - 1 - index) * BYTE_BITS;
    bytes.push_back(static_cast<std::uint8_t>(integer.value >> shift));
  }
}

void appendHeader(std::vector<std::uint8_t>& bytes, std::uint8_t version,
                  const HeaderCounts& counts)
{
  for (const auto value : {MAGIC_T, MAGIC_Z, MAGIC_I, MAGIC_F, version}) {
    bytes.push_back(value);
  }
  bytes.insert(bytes.end(), 15, std::uint8_t{0});
  for (const auto value : {counts.isUtc, counts.isStd, counts.leap, counts.time,
                           counts.type, counts.chars}) {
    appendInteger(bytes, u32(value));
  }
}
}

Integer u32(std::uint32_t value)
{
  return Integer{.value = value, .width = 4};
}

Integer i32(std::int32_t value)
{
  return Integer{.value = static_cast<std::uint32_t>(value), .width = 4};
}

Integer i64(std::int64_t value)
{
  return Integer{.value = static_cast<std::uint64_t>(value), .width = 8};
}

std::vector<std::uint8_t> encodeTzif(const TzifSpec& spec)
{
  auto bytes = std::vector<std::uint8_t>{};
  appendHeader(bytes, spec.version, HeaderCounts{.type = 1, .chars = 1});
  appendInteger(bytes, i32(0));
  bytes.push_back(0);
  bytes.push_back(0);
  bytes.push_back(0);

  appendHeader(bytes, spec.version,
               HeaderCounts{.isUtc = static_cast<std::uint32_t>(
                                spec.utcIndicators.size()),
                            .isStd = static_cast<std::uint32_t>(
                                spec.standardIndicators.size()),
                            .leap = static_cast<std::uint32_t>(
                                spec.leapTimes.size()),
                            .time = static_cast<std::uint32_t>(
                                spec.transitionTimes.size()),
                            .type =
                                static_cast<std::uint32_t>(spec.types.size()),
                            .chars = static_cast<std::uint32_t>(
                                spec.designations.size())});
  for (const auto time : spec.transitionTimes) {
    appendInteger(bytes, i64(time));
  }
  bytes.insert(bytes.end(), spec.transitionTypes.begin(),
               spec.transitionTypes.end());
  for (const auto& type : spec.types) {
    appendInteger(bytes, i32(type.utcOffsetSeconds));
    bytes.push_back(static_cast<std::uint8_t>(type.isDst));
    bytes.push_back(type.designation);
  }
  for (const auto character : spec.designations) {
    bytes.push_back(static_cast<std::uint8_t>(character));
  }
  for (const auto time : spec.leapTimes) {
    appendInteger(bytes, i64(time));
    appendInteger(bytes, i32(0));
  }
  bytes.insert(bytes.end(), spec.standardIndicators.begin(),
               spec.standardIndicators.end());
  bytes.insert(bytes.end(), spec.utcIndicators.begin(),
               spec.utcIndicators.end());
  bytes.push_back(NEWLINE);
  for (const auto character : spec.footer) {
    bytes.push_back(static_cast<std::uint8_t>(character));
  }
  bytes.push_back(NEWLINE);
  return bytes;
}

std::vector<std::uint8_t> encodePacked(const PackedSpec& spec)
{
  const auto count = spec.entries.size();
  const auto dataOffset = PACKED_HEADER_SIZE + count * PACKED_INDEX_SIZE;
  auto index = std::vector<std::uint8_t>{};
  auto data = std::vector<std::uint8_t>{};
  for (const auto& entry : spec.entries) {
    for (auto position = std::size_t{0}; position < PACKED_NAME_SIZE;
         ++position) {
      index.push_back(position < entry.name.size()
                          ? static_cast<std::uint8_t>(entry.name[position])
                          : std::uint8_t{0});
    }
    appendInteger(index, u32(static_cast<std::uint32_t>(data.size())));
    appendInteger(index, u32(static_cast<std::uint32_t>(entry.blob.size())));
    appendInteger(index, u32(0));
    data.insert(data.end(), entry.blob.begin(), entry.blob.end());
  }
  auto bytes = std::vector<std::uint8_t>{};
  for (auto position = std::size_t{0}; position < PACKED_VERSION_SIZE;
       ++position) {
    bytes.push_back(position < spec.version.size()
                        ? static_cast<std::uint8_t>(spec.version[position])
                        : std::uint8_t{0});
  }
  appendInteger(bytes, u32(static_cast<std::uint32_t>(PACKED_HEADER_SIZE)));
  appendInteger(bytes, u32(static_cast<std::uint32_t>(dataOffset)));
  appendInteger(bytes,
                u32(static_cast<std::uint32_t>(dataOffset + data.size())));
  bytes.insert(bytes.end(), index.begin(), index.end());
  bytes.insert(bytes.end(), data.begin(), data.end());
  return bytes;
}

void patch(std::vector<std::uint8_t>& bytes, const Patch& change)
{
  auto encoded = std::vector<std::uint8_t>{};
  appendInteger(encoded, change.integer);
  std::ranges::copy(encoded,
                    bytes.begin() + static_cast<std::ptrdiff_t>(change.offset));
}
}
