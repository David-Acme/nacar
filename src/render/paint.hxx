#pragma once

#include "render/display-list.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::render
{
struct Target
{
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::size_t stride = 0;
  std::span<std::byte> pixels;
};

struct PixelRect
{
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::int32_t width = 0;
  std::int32_t height = 0;
};

struct PaintRequest
{
  const DisplayList& list;
  Target target;
  std::span<const PixelRect> damage;
};

Result<void> paint(const PaintRequest& request);
}
