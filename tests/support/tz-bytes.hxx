#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nacar::tz_fixture
{
inline constexpr std::size_t V2_HEADER_OFFSET = 51;

struct Integer
{
  std::uint64_t value = 0;
  std::size_t width = 0;
};

struct Patch
{
  std::size_t offset = 0;
  Integer integer;
};

struct TypeSpec
{
  std::int32_t utcOffsetSeconds = 0;
  bool isDst = false;
  std::uint8_t designation = 0;
};

struct TzifSpec
{
  std::vector<std::int64_t> transitionTimes;
  std::vector<std::uint8_t> transitionTypes;
  std::vector<TypeSpec> types = {TypeSpec{}};
  std::string designations = std::string{"UTC\0", 4};
  std::vector<std::int64_t> leapTimes;
  std::vector<std::uint8_t> standardIndicators;
  std::vector<std::uint8_t> utcIndicators;
  std::string footer;
  std::uint8_t version = '2';
};

struct PackedEntry
{
  std::string name;
  std::vector<std::uint8_t> blob;
};

struct PackedSpec
{
  std::string version = "tzdata2026f";
  std::vector<PackedEntry> entries;
};

Integer u32(std::uint32_t value);
Integer i32(std::int32_t value);
Integer i64(std::int64_t value);
std::vector<std::uint8_t> encodeTzif(const TzifSpec& spec);
std::vector<std::uint8_t> encodePacked(const PackedSpec& spec);
void patch(std::vector<std::uint8_t>& bytes, const Patch& change);
}
