#include "runtime/catalog/element-catalog.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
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

constexpr auto MICRO_PER_DP = std::int64_t{1000000};
constexpr auto OPAQUE_BLACK = std::int64_t{0x000000FF};

constexpr auto RECT_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = PropertyType::length},
    {.name = "y", .type = PropertyType::length},
    {.name = "width", .type = PropertyType::length},
    {.name = "height", .type = PropertyType::length},
    {.name = "inset", .type = PropertyType::length},
    {.name = "radius", .type = PropertyType::length},
    {.name = "color", .type = PropertyType::color},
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

constexpr auto TEXT_PROPERTIES = std::to_array<CatalogProperty>({
    {.name = "x", .type = PropertyType::length},
    {.name = "y", .type = PropertyType::length},
    {.name = "width", .type = PropertyType::length},
    {.name = "height", .type = PropertyType::length},
    {.name = "inset", .type = PropertyType::length},
    {.name = "text", .type = PropertyType::string},
    {.name = "color",
     .type = PropertyType::color,
     .defaultNumber = OPAQUE_BLACK},
    {.name = "fontSize",
     .type = PropertyType::length,
     .defaultNumber = 14 * MICRO_PER_DP},
});

constexpr auto CATALOG = std::to_array<CatalogElement>({
    {.name = "Item", .properties = ITEM_PROPERTIES, .signals = {}},
    {.name = "Rect", .properties = RECT_PROPERTIES, .signals = {}},
    {.name = "Toggle",
     .properties = TOGGLE_PROPERTIES,
     .signals = TOGGLE_SIGNALS},
    {.name = "Text", .properties = TEXT_PROPERTIES, .signals = {}},
});

static_assert(std::ranges::all_of(CATALOG,
                                  [](const CatalogElement& element) {
                                    return element.properties.size() <=
                                           MAX_CATALOG_PROPERTIES;
                                  }),
              "every catalog element fits in the 32-bit explicit mask");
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
