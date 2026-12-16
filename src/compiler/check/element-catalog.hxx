#pragma once

#include "compiler/check/check.hxx"

#include <cstdint>
#include <span>
#include <string_view>

namespace nacar::check
{
inline constexpr std::uint32_t ITEM_ELEMENT = 0;
inline constexpr std::uint32_t ITEM_PROPERTY_COUNT = 5;

struct CatalogProperty
{
  std::string_view name;
  TypeKind type = TypeKind::unknown;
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
