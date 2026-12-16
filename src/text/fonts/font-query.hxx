#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace nacar::text::fonts
{
inline constexpr std::uint16_t MIN_WEIGHT = 1;
inline constexpr std::uint16_t MAX_WEIGHT = 1000;
inline constexpr std::uint16_t REGULAR_WEIGHT = 400;
inline constexpr std::uint16_t MIN_STRETCH = 50;
inline constexpr std::uint16_t MAX_STRETCH = 200;
inline constexpr std::uint16_t REGULAR_STRETCH = 100;
inline constexpr std::size_t MAX_FALLBACK_CANDIDATES = 8;
inline constexpr std::size_t MAX_FALLBACK_CODE_POINTS = 4096;
inline constexpr char32_t MAX_CODE_POINT = 0x10FFFF;

enum class Slant : std::uint8_t
{
  upright,
  italic,
  oblique
};

struct FontFile
{
  std::string path{std::string_view{}};
  std::uint32_t faceIndex = 0;
};

struct FontQuery
{
  std::string family{std::string_view{}};
  std::string locale{std::string_view{}};
  std::uint16_t weight = REGULAR_WEIGHT;
  Slant slant = Slant::upright;
  std::uint16_t stretch = REGULAR_STRETCH;
};

struct FallbackQuery
{
  std::string primaryFamily{std::string_view{}};
  std::string locale{std::string_view{}};
  std::span<const char32_t> codePoints{std::span<const char32_t>{}};
};
}
