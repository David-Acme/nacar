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

constexpr bool
startsWithItemProperties(std::span<const CatalogProperty> properties)
{
  const auto items = std::span{ITEM_PROPERTIES};
  if (properties.size() < items.size()) {
    return false;
  }
  for (auto index = std::size_t{0}; index < items.size(); ++index) {
    if (properties[index].name != items[index].name ||
        properties[index].type != PropertyType::length) {
      return false;
    }
  }
  return true;
}

static_assert(std::ranges::all_of(CATALOG,
                                  [](const CatalogElement& element) {
                                    return element.properties.size() <=
                                           MAX_CATALOG_PROPERTIES;
                                  }),
              "every catalog element fits in the 32-bit explicit mask");
static_assert(CATALOG[ITEM_ELEMENT].name == "Item",
              "the Item element is at ITEM_ELEMENT");
static_assert(ITEM_PROPERTIES.size() == ITEM_PROPERTY_COUNT,
              "Item has ITEM_PROPERTY_COUNT properties");
static_assert(ITEM_PROPERTIES[ITEM_X_LOCAL].name == "x",
              "x is at ITEM_X_LOCAL");
static_assert(ITEM_PROPERTIES[ITEM_Y_LOCAL].name == "y",
              "y is at ITEM_Y_LOCAL");
static_assert(ITEM_PROPERTIES[ITEM_WIDTH_LOCAL].name == "width",
              "width is at ITEM_WIDTH_LOCAL");
static_assert(ITEM_PROPERTIES[ITEM_HEIGHT_LOCAL].name == "height",
              "height is at ITEM_HEIGHT_LOCAL");
static_assert(ITEM_PROPERTIES[ITEM_INSET_LOCAL].name == "inset",
              "inset is at ITEM_INSET_LOCAL");
static_assert(RECT_PROPERTIES[RECT_RADIUS_LOCAL].name == "radius",
              "radius is at RECT_RADIUS_LOCAL");
static_assert(RECT_PROPERTIES[RECT_COLOR_LOCAL].name == "color",
              "color is at RECT_COLOR_LOCAL");
static_assert(TEXT_PROPERTIES[TEXT_TEXT_LOCAL].name == "text",
              "text is at TEXT_TEXT_LOCAL");
static_assert(TEXT_PROPERTIES[TEXT_COLOR_LOCAL].name == "color",
              "color is at TEXT_COLOR_LOCAL");
static_assert(TEXT_PROPERTIES[TEXT_FONT_SIZE_LOCAL].name == "fontSize",
              "fontSize is at TEXT_FONT_SIZE_LOCAL");
static_assert(startsWithItemProperties(RECT_PROPERTIES),
              "Rect starts with the five Item length properties");
static_assert(startsWithItemProperties(TOGGLE_PROPERTIES),
              "Toggle starts with the five Item length properties");
static_assert(startsWithItemProperties(TEXT_PROPERTIES),
              "Text starts with the five Item length properties");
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
