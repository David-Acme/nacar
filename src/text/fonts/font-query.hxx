#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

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
inline constexpr std::size_t MAX_FONT_AXES = 16;
inline constexpr std::uint32_t FACE_INDEX_MASK = 0xFFFF;
inline constexpr std::uint32_t NAMED_INSTANCE_SHIFT = 16;

enum class Slant : std::uint8_t
{
  upright,
  italic,
  oblique
};

struct FontAxisValue
{
  std::uint32_t tag = 0;
  float value = 0.0F;
};

struct FontFile
{
  std::string path;
  std::uint32_t faceIndex = 0;
  std::uint16_t namedInstance = 0;
  std::uint8_t axisCount = 0;
  std::array<FontAxisValue, MAX_FONT_AXES> axes{};
  std::uint16_t requestedWeight = 0;
  Slant requestedSlant = Slant::upright;
};

struct FontQuery
{
  std::string family;
  std::string locale;
  std::uint16_t weight = REGULAR_WEIGHT;
  Slant slant = Slant::upright;
  std::uint16_t stretch = REGULAR_STRETCH;
};

struct FallbackQuery
{
  std::string primaryFamily;
  std::string locale;
  std::span<const char32_t> codePoints;
  std::uint16_t weight = REGULAR_WEIGHT;
  Slant slant = Slant::upright;
};
}
