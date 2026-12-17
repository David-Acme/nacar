#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace nacar::plural_format
{
constexpr std::string_view MAGIC = "NPLR";
constexpr std::uint32_t VERSION = 1;
constexpr std::size_t HEADER_SIZE = 12;
constexpr std::size_t KEY_SIZE = 12;
constexpr std::size_t ENTRY_SIZE = KEY_SIZE + 8;
constexpr std::uint32_t NO_MODULUS = 0;

enum class Operand : std::uint8_t
{
  n,
  i,
  f,
  t,
  v,
  w,
  c
};

constexpr std::uint8_t OPERAND_COUNT = 7;
constexpr std::uint8_t CATEGORY_COUNT = 6;
}
