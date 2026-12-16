#include "runtime/catalog/element-catalog.hxx"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace nacar::catalog
{
namespace
{
constexpr auto ITEM_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = PropertyType::length},
    {.name = "y", .type = PropertyType::length},
    {.name = "width", .type = PropertyType::length},
    {.name = "height", .type = PropertyType::length},
    {.name = "inset", .type = PropertyType::length},
});

constexpr auto RECT_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = PropertyType::length},
    {.name = "y", .type = PropertyType::length},
    {.name = "width", .type = PropertyType::length},
    {.name = "height", .type = PropertyType::length},
    {.name = "inset", .type = PropertyType::length},
    {.name = "radius", .type = PropertyType::length},
});

constexpr auto TOGGLE_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = PropertyType::length},
    {.name = "y", .type = PropertyType::length},
    {.name = "width", .type = PropertyType::length},
    {.name = "height", .type = PropertyType::length},
    {.name = "inset", .type = PropertyType::length},
    {.name = "enabled", .type = PropertyType::boolean},
    {.name = "checked", .type = PropertyType::boolean},
});

constexpr auto TOGGLE_SIGNALS = std::to_array<std::string_view>({"toggled"});

constexpr auto CATALOG = std::to_array<CatalogElement>({
    {.name = "Item", .properties = ITEM_PROPERTIES, .signals = {}},
    {.name = "Rect", .properties = RECT_PROPERTIES, .signals = {}},
    {.name = "Toggle",
     .properties = TOGGLE_PROPERTIES,
     .signals = TOGGLE_SIGNALS},
});
}

std::span<const CatalogElement> catalogElements()
{
  return CATALOG;
}

std::uint32_t findCatalogElement(std::string_view name)
{
  const auto found = std::ranges::find(CATALOG, name, &CatalogElement::name);
  if (found == CATALOG.end()) {
    return NOT_FOUND;
  }
  return static_cast<std::uint32_t>(found - CATALOG.begin());
}
}
