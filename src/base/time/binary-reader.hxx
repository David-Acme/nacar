#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace nacar::tz_detail
{
inline constexpr std::uint32_t BYTE_BITS = 8;
inline constexpr std::size_t SIZE_OF_U32 = 4;
inline constexpr std::size_t SIZE_OF_U64 = 8;

constexpr std::uint32_t readU32(std::span<const std::uint8_t> bytes,
                                std::size_t offset)
{
  auto value = std::uint32_t{0};
  for (auto index = std::size_t{0}; index < SIZE_OF_U32; ++index) {
    value = (value << BYTE_BITS) | std::uint32_t{bytes[offset + index]};
  }
  return value;
}

constexpr std::int32_t readI32(std::span<const std::uint8_t> bytes,
                               std::size_t offset)
{
  return static_cast<std::int32_t>(readU32(bytes, offset));
}

constexpr std::int64_t readI64(std::span<const std::uint8_t> bytes,
                               std::size_t offset)
{
  auto value = std::uint64_t{0};
  for (auto index = std::size_t{0}; index < SIZE_OF_U64; ++index) {
    value = (value << BYTE_BITS) | std::uint64_t{bytes[offset + index]};
  }
  return static_cast<std::int64_t>(value);
}
}
