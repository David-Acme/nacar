#pragma once

#include "text/fonts/font-query.hxx"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::text::fonts
{
inline constexpr std::size_t NO_FACE = static_cast<std::size_t>(-1);

struct SystemFace
{
  std::string path{std::string_view{}};
  std::string family{std::string_view{}};
  std::string locale{std::string_view{}};
  std::uint16_t weight = REGULAR_WEIGHT;
  bool italic = false;
  std::uint32_t faceIndex = 0;
};

struct FaceWish
{
  std::string_view family{std::string_view{}};
  std::string_view locale{std::string_view{}};
  std::uint16_t weight = REGULAR_WEIGHT;
  bool italic = false;
};

std::string familyKeyOfName(std::string_view name);
std::string familyKeyOfPath(std::string_view path);
std::string_view languageOf(std::string_view locale);
std::size_t bestFace(const std::vector<SystemFace>& faces,
                     const FaceWish& wish);
std::vector<std::size_t> fallbackOrder(const std::vector<SystemFace>& faces,
                                       std::string_view primaryFamily,
                                       std::string_view locale);
}
