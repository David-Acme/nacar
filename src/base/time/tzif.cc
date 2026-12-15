#include "base/time/tzif.hxx"

#include "base/time/binary-reader.hxx"
#include "base/time/posix-tz.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::tz_detail
{
namespace
{
using Bytes = std::span<const std::uint8_t>;

constexpr std::size_t HEADER_SIZE = 44;
constexpr std::size_t COUNTS_OFFSET = 20;
constexpr std::size_t VERSION_OFFSET = 4;
constexpr std::size_t TYPE_SIZE = 6;
constexpr std::size_t V1_TIME_SIZE = 4;
constexpr std::size_t V1_LEAP_SIZE = 8;
constexpr std::size_t V2_TIME_SIZE = 8;
constexpr std::size_t V2_LEAP_SIZE = 12;
constexpr std::uint8_t VERSION_1 = 0;
constexpr std::uint8_t VERSION_2 = '2';
constexpr std::uint8_t VERSION_3 = '3';
constexpr std::uint8_t VERSION_4 = '4';
constexpr std::uint8_t NEWLINE = '\n';
constexpr std::uint8_t NUL = 0;
constexpr std::string_view MAGIC = "TZif";

struct Counts
{
  std::uint32_t isUtc = 0;
  std::uint32_t isStd = 0;
  std::uint32_t leap = 0;
  std::uint32_t time = 0;
  std::uint32_t type = 0;
  std::uint32_t chars = 0;
};

struct BlockRequest
{
  std::size_t start = 0;
  std::size_t timeSize = 0;
  std::size_t leapSize = 0;
};

struct Block
{
  Counts counts;
  std::size_t start = 0;
  std::size_t end = 0;
  std::size_t timeSize = 0;
  std::size_t leapSize = 0;
};

struct Layout
{
  Bytes bytes;
  Counts counts;
  std::size_t times = 0;
  std::size_t indexes = 0;
  std::size_t types = 0;
  std::size_t designations = 0;
  std::size_t leaps = 0;
  std::size_t footer = 0;
  std::size_t timeSize = 0;
  std::size_t leapSize = 0;
};

bool hasMagic(Bytes bytes, std::size_t offset)
{
  return std::ranges::equal(bytes.subspan(offset, MAGIC.size()), MAGIC,
                            [](std::uint8_t value, char expected) {
                              return static_cast<char>(value) == expected;
                            });
}

Counts readCounts(Bytes bytes, std::size_t start)
{
  const auto at = start + COUNTS_OFFSET;
  return Counts{.isUtc = readU32(bytes, at),
                .isStd = readU32(bytes, at + 4),
                .leap = readU32(bytes, at + 8),
                .time = readU32(bytes, at + 12),
                .type = readU32(bytes, at + 16),
                .chars = readU32(bytes, at + 20)};
}

std::uint64_t blockBytes(const Counts& counts, const BlockRequest& request)
{
  return HEADER_SIZE + std::uint64_t{counts.time} * (request.timeSize + 1) +
         std::uint64_t{counts.type} * TYPE_SIZE + counts.chars +
         std::uint64_t{counts.leap} * request.leapSize + counts.isStd +
         counts.isUtc;
}

bool countsAreValid(const Counts& counts)
{
  const auto indicatorValid = [&counts](std::uint32_t indicator) {
    return indicator == 0 || indicator == counts.type;
  };
  return counts.type != 0 && counts.chars != 0 &&
         indicatorValid(counts.isUtc) && indicatorValid(counts.isStd);
}

Result<Block> blockAt(Bytes bytes, const BlockRequest& request)
{
  const auto start = request.start;
  if (start > bytes.size() || bytes.size() - start < HEADER_SIZE ||
      !hasMagic(bytes, start)) {
    return fail(time_errors::INVALID_TZIF, "TZif header missing or truncated");
  }
  const auto counts = readCounts(bytes, start);
  if (!countsAreValid(counts)) {
    return fail(time_errors::INVALID_TZIF, "TZif counts are out of range");
  }
  const auto size = blockBytes(counts, request);
  if (size > bytes.size() - start) {
    return fail(time_errors::INVALID_TZIF, "TZif data block exceeds the file");
  }
  return Block{.counts = counts,
               .start = start,
               .end = start + static_cast<std::size_t>(size),
               .timeSize = request.timeSize,
               .leapSize = request.leapSize};
}

Layout layoutOf(Bytes bytes, const Block& block)
{
  const auto& counts = block.counts;
  const auto times = block.start + HEADER_SIZE;
  const auto indexes = times + std::size_t{counts.time} * block.timeSize;
  const auto types = indexes + counts.time;
  const auto designations = types + std::size_t{counts.type} * TYPE_SIZE;
  const auto leaps = designations + counts.chars;
  const auto footer = leaps + std::size_t{counts.leap} * block.leapSize +
                      counts.isStd + counts.isUtc;
  return Layout{.bytes = bytes,
                .counts = counts,
                .times = times,
                .indexes = indexes,
                .types = types,
                .designations = designations,
                .leaps = leaps,
                .footer = footer,
                .timeSize = block.timeSize,
                .leapSize = block.leapSize};
}

Result<std::vector<std::int64_t>> readTransitionTimes(const Layout& layout)
{
  auto times = std::vector<std::int64_t>{};
  times.reserve(layout.counts.time);
  for (auto index = std::size_t{0}; index < layout.counts.time; ++index) {
    const auto value =
        readI64(layout.bytes, layout.times + index * layout.timeSize);
    if (!times.empty() && value <= times.back()) {
      return fail(time_errors::INVALID_TZIF,
                  "transition times are not strictly ascending");
    }
    times.push_back(value);
  }
  return times;
}

Result<std::vector<std::uint8_t>> readTransitionTypes(const Layout& layout)
{
  auto types = std::vector<std::uint8_t>{};
  types.reserve(layout.counts.time);
  for (auto index = std::size_t{0}; index < layout.counts.time; ++index) {
    const auto value = layout.bytes[layout.indexes + index];
    if (value >= layout.counts.type) {
      return fail(time_errors::INVALID_TZIF,
                  "transition type index is out of range");
    }
    types.push_back(value);
  }
  return types;
}

std::optional<std::size_t> lastNulOf(Bytes designations)
{
  auto last = std::optional<std::size_t>{};
  for (auto index = std::size_t{0}; index < designations.size(); ++index) {
    if (designations[index] == NUL) {
      last = index;
    }
  }
  return last;
}

Result<std::vector<TzifType>> readTypes(const Layout& layout)
{
  const auto designations =
      layout.bytes.subspan(layout.designations, layout.counts.chars);
  const auto lastNul = lastNulOf(designations);
  if (!lastNul) {
    return fail(time_errors::INVALID_TZIF,
                "time zone designations have no NUL terminator");
  }
  auto types = std::vector<TzifType>{};
  types.reserve(layout.counts.type);
  for (auto index = std::size_t{0}; index < layout.counts.type; ++index) {
    const auto at = layout.types + index * TYPE_SIZE;
    const auto offset = readI32(layout.bytes, at);
    const auto isDst = layout.bytes[at + 4];
    const auto designation = layout.bytes[at + 5];
    if (offset < MIN_UTC_OFFSET_SECONDS || offset > MAX_UTC_OFFSET_SECONDS) {
      return fail(time_errors::INVALID_TZIF, "UTC offset is out of range");
    }
    if (isDst > 1) {
      return fail(time_errors::INVALID_TZIF, "isdst is neither 0 nor 1");
    }
    if (designation >= layout.counts.chars || designation > *lastNul) {
      return fail(time_errors::INVALID_TZIF,
                  "designation index is out of range");
    }
    types.push_back(TzifType{.utcOffsetSeconds = offset, .isDst = isDst == 1});
  }
  return types;
}

Result<void> checkLeapRecords(const Layout& layout)
{
  for (auto index = std::size_t{0}; index < layout.counts.leap; ++index) {
    const auto value =
        readI64(layout.bytes, layout.leaps + index * layout.leapSize);
    if (index > 0 &&
        value <= readI64(layout.bytes,
                         layout.leaps + (index - 1) * layout.leapSize)) {
      return fail(time_errors::INVALID_TZIF,
                  "leap second times are not strictly ascending");
    }
  }
  return {};
}

Result<std::string> readFooter(const Layout& layout)
{
  if (layout.footer >= layout.bytes.size() ||
      layout.bytes[layout.footer] != NEWLINE) {
    return fail(time_errors::INVALID_TZIF, "TZif footer is missing");
  }
  const auto text = layout.bytes.subspan(layout.footer + 1);
  const auto close = std::ranges::find(text, NEWLINE);
  if (close == text.end()) {
    return fail(time_errors::INVALID_TZIF, "TZif footer is not terminated");
  }
  if (close + 1 != text.end()) {
    return fail(time_errors::INVALID_TZIF, "TZif data follows the footer");
  }
  auto footer = std::string{};
  footer.reserve(text.size() - 1);
  for (const auto value : text.first(text.size() - 1)) {
    footer.push_back(static_cast<char>(value));
  }
  return footer;
}

Result<std::optional<PosixTzRule>> parseFooter(std::string_view text)
{
  if (text.empty()) {
    return std::optional<PosixTzRule>{};
  }
  auto rule = parsePosixTz(text);
  if (!rule) {
    return tl::unexpected<Error>{rule.error()};
  }
  return std::optional<PosixTzRule>{std::move(*rule)};
}

Result<TzifData> parseBody(const Layout& layout)
{
  auto times = readTransitionTimes(layout);
  if (!times) {
    return tl::unexpected<Error>{times.error()};
  }
  auto indexes = readTransitionTypes(layout);
  if (!indexes) {
    return tl::unexpected<Error>{indexes.error()};
  }
  auto types = readTypes(layout);
  if (!types) {
    return tl::unexpected<Error>{types.error()};
  }
  const auto leaps = checkLeapRecords(layout);
  if (!leaps) {
    return tl::unexpected<Error>{leaps.error()};
  }
  auto footer = readFooter(layout);
  if (!footer) {
    return tl::unexpected<Error>{footer.error()};
  }
  auto rule = parseFooter(*footer);
  if (!rule) {
    return tl::unexpected<Error>{rule.error()};
  }
  return TzifData{.transitionTimes = std::move(*times),
                  .transitionTypes = std::move(*indexes),
                  .types = std::move(*types),
                  .footer = std::move(*rule)};
}
}

Result<TzifData> parseTzif(std::span<const std::uint8_t> bytes)
{
  const auto version1 = blockAt(bytes, BlockRequest{.start = 0,
                                                    .timeSize = V1_TIME_SIZE,
                                                    .leapSize = V1_LEAP_SIZE});
  if (!version1) {
    return tl::unexpected<Error>{version1.error()};
  }
  const auto version = bytes[VERSION_OFFSET];
  if (version == VERSION_1) {
    return fail(time_errors::INVALID_TZIF,
                "version 1 data only, the 64-bit data is missing");
  }
  if (version != VERSION_2 && version != VERSION_3 && version != VERSION_4) {
    return fail(time_errors::INVALID_TZIF, "unknown TZif version");
  }
  const auto version2 = blockAt(bytes, BlockRequest{.start = version1->end,
                                                    .timeSize = V2_TIME_SIZE,
                                                    .leapSize = V2_LEAP_SIZE});
  if (!version2) {
    return tl::unexpected<Error>{version2.error()};
  }
  return parseBody(layoutOf(bytes, *version2));
}
}
