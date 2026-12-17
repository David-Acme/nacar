#pragma once

#include "text/fonts/font-query.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::text::fonts
{
inline constexpr std::size_t NO_FACE = static_cast<std::size_t>(-1);

struct SystemFace
{
  std::string path;
  std::string family;
  std::string locale;
  std::uint16_t weight = REGULAR_WEIGHT;
  bool italic = false;
  std::uint32_t faceIndex = 0;
  std::size_t axisCount = 0;
  std::array<FontAxisValue, MAX_FONT_AXES> axes{};
};

struct FaceWish
{
  std::string_view family;
  std::string_view locale;
  std::uint16_t weight = REGULAR_WEIGHT;
  bool italic = false;
};

std::string familyKeyOfName(std::string_view name);
std::string familyKeyOfPath(std::string_view path);
std::string_view languageOf(std::string_view locale);
std::size_t bestFace(const std::vector<SystemFace>& faces,
                     const FaceWish& wish);
struct FallbackOrderSpec
{
  const std::vector<SystemFace>& faces;
  std::string_view primaryFamily;
  std::string_view locale;
};

std::vector<std::size_t> fallbackOrder(FallbackOrderSpec spec);

template <typename AxisAt>
void setAxes(SystemFace& face, std::size_t count, AxisAt axisAt)
{
  face.axisCount = count;
  const auto axes = std::span{face.axes}.first(std::min(count, MAX_FONT_AXES));
  for (auto index = std::size_t{0}; index < axes.size(); ++index) {
    axes[index] = axisAt(index);
  }
}

Result<void> fontFileOf(const SystemFace& face, FontFile& out);
}
