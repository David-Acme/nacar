#pragma once

#include <cstdint>

namespace nacar::reactive
{
using CellId = std::uint32_t;
using BindingIndex = std::uint32_t;

enum class CellKind : std::uint8_t
{
  source,
  derived
};
}
