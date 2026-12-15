#pragma once

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::tz_detail
{
struct PackedZone
{
  std::string name;
  std::size_t offset = 0;
  std::size_t length = 0;
};

struct PackedTzdata
{
  std::span<const std::uint8_t> bytes;
  std::vector<PackedZone> zones;
};

Result<PackedTzdata> parsePackedTzdata(std::span<const std::uint8_t> bytes);
std::optional<std::span<const std::uint8_t>>
findZone(const PackedTzdata& tzdata, std::string_view name);
}
