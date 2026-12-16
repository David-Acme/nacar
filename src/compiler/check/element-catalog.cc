#include "compiler/check/element-catalog.hxx"

#include "compiler/check/check.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace nacar::check
{
namespace
{
constexpr auto ITEM_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = TypeKind::length},
    {.name = "y", .type = TypeKind::length},
    {.name = "width", .type = TypeKind::length},
    {.name = "height", .type = TypeKind::length},
    {.name = "inset", .type = TypeKind::length},
});

constexpr auto RECT_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = TypeKind::length},
    {.name = "y", .type = TypeKind::length},
    {.name = "width", .type = TypeKind::length},
    {.name = "height", .type = TypeKind::length},
    {.name = "inset", .type = TypeKind::length},
    {.name = "radius", .type = TypeKind::length},
});

constexpr auto TOGGLE_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = TypeKind::length},
    {.name = "y", .type = TypeKind::length},
    {.name = "width", .type = TypeKind::length},
    {.name = "height", .type = TypeKind::length},
    {.name = "inset", .type = TypeKind::length},
    {.name = "enabled", .type = TypeKind::boolean},
    {.name = "checked", .type = TypeKind::boolean},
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
  for (auto index = std::size_t{0}; index < CATALOG.size(); ++index) {
    if (CATALOG[index].name == name) {
      return static_cast<std::uint32_t>(index);
    }
  }
  return NO_INDEX;
}
}
