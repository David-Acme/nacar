#include "runtime/catalog/element-catalog.hxx"

#include <catch2/catch_test_macros.hpp>
#include <string_view>

TEST_CASE("the element catalog lists Item, Rect, Toggle and Text in order",
          "[runtime-catalog]")
{
  const auto elements = nacar::catalog::catalogElements();
  REQUIRE(elements.size() == 4);
  CHECK(elements[nacar::catalog::ITEM_ELEMENT].name == "Item");
  CHECK(nacar::catalog::findCatalogElement("Item") == 0);
  CHECK(nacar::catalog::findCatalogElement("Rect") == 1);
  CHECK(nacar::catalog::findCatalogElement("Toggle") == 2);
  CHECK(nacar::catalog::findCatalogElement("Text") == 3);
  CHECK(nacar::catalog::findCatalogElement("Gizmo") ==
        nacar::catalog::NOT_FOUND);
  CHECK(elements[0].properties.size() == nacar::catalog::ITEM_PROPERTY_COUNT);
  CHECK(elements[1].properties.size() == 7);
  CHECK(elements[2].properties.size() == 7);
  REQUIRE(elements[2].signals.size() == 1);
  CHECK(elements[2].signals[0] == "toggled");
  CHECK(elements[3].properties.size() == 8);
  CHECK(elements[3].signals.empty());
}

TEST_CASE("Rect and Text declare their colour and font size with the defaults "
          "the brief gives",
          "[runtime-catalog]")
{
  const auto elements = nacar::catalog::catalogElements();
  CHECK(elements[1].properties[6].name == "color");
  CHECK(elements[1].properties[6].type == nacar::catalog::PropertyType::color);
  CHECK(elements[1].properties[6].defaultNumber == 0);
  CHECK(elements[3].properties[5].name == "text");
  CHECK(elements[3].properties[5].type == nacar::catalog::PropertyType::string);
  CHECK(elements[3].properties[5].defaultText.empty());
  CHECK(elements[3].properties[6].name == "color");
  CHECK(elements[3].properties[6].type == nacar::catalog::PropertyType::color);
  CHECK(elements[3].properties[6].defaultNumber == 0x000000FF);
  CHECK(elements[3].properties[7].name == "fontSize");
  CHECK(elements[3].properties[7].type == nacar::catalog::PropertyType::length);
  CHECK(elements[3].properties[7].defaultNumber == 14000000);
}

TEST_CASE("every catalog property has the type its element declares",
          "[runtime-catalog]")
{
  const auto elements = nacar::catalog::catalogElements();
  for (const auto& property : elements[0].properties) {
    CHECK(property.type == nacar::catalog::PropertyType::length);
  }
  CHECK(elements[2].properties[5].name == "enabled");
  CHECK(elements[2].properties[5].type ==
        nacar::catalog::PropertyType::boolean);
  CHECK(elements[2].properties[6].name == "checked");
  CHECK(elements[2].properties[6].type ==
        nacar::catalog::PropertyType::boolean);
}

TEST_CASE("a name that is not a catalog element is not found",
          "[runtime-catalog]")
{
  CHECK(nacar::catalog::findCatalogElement("") == nacar::catalog::NOT_FOUND);
  CHECK(nacar::catalog::findCatalogElement("item") ==
        nacar::catalog::NOT_FOUND);
  CHECK(nacar::catalog::findCatalogElement(std::string_view{"Rect\0x", 6}) ==
        nacar::catalog::NOT_FOUND);
}
