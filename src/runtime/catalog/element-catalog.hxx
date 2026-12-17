#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>

namespace nacar::catalog
{
inline constexpr std::uint32_t ITEM_ELEMENT = 0;
inline constexpr std::uint32_t ITEM_PROPERTY_COUNT = 5;
inline constexpr std::uint32_t ITEM_X_LOCAL = 0;
inline constexpr std::uint32_t ITEM_Y_LOCAL = 1;
inline constexpr std::uint32_t ITEM_WIDTH_LOCAL = 2;
inline constexpr std::uint32_t ITEM_HEIGHT_LOCAL = 3;
inline constexpr std::uint32_t ITEM_INSET_LOCAL = 4;
inline constexpr std::uint32_t RECT_RADIUS_LOCAL = 5;
inline constexpr std::uint32_t RECT_COLOR_LOCAL = 6;
inline constexpr std::uint32_t TEXT_TEXT_LOCAL = 5;
inline constexpr std::uint32_t TEXT_COLOR_LOCAL = 6;
inline constexpr std::uint32_t TEXT_FONT_SIZE_LOCAL = 7;
inline constexpr std::int64_t MICRO_PER_DP = 1000000;
inline constexpr std::uint32_t NOT_FOUND =
    std::numeric_limits<std::uint32_t>::max();
inline constexpr std::string_view NO_TEXT{};
inline constexpr std::size_t MAX_CATALOG_PROPERTIES = 8;

enum class PropertyType : std::uint8_t
{
  boolean,
  string,
  length,
  color
};

struct CatalogProperty
{
  std::string_view name;
  PropertyType type = PropertyType::length;
  std::int64_t defaultNumber = 0;
  std::string_view defaultText = NO_TEXT;
};

struct CatalogElement
{
  std::string_view name;
  std::span<const CatalogProperty> properties;
  std::span<const std::string_view> signals;
};

std::span<const CatalogElement> catalogElements();
std::uint32_t findCatalogElement(std::string_view name);
}
