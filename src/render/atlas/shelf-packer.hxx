#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace nacar::render
{
struct PackedPosition
{
  std::uint32_t x;
  std::uint32_t y;
};

class ShelfPacker
{
public:
  ShelfPacker(std::uint32_t size, std::uint32_t padding);

  std::optional<PackedPosition> allocate(std::uint32_t width,
                                         std::uint32_t height);
  void reset() noexcept;

private:
  struct Shelf
  {
    std::uint32_t y;
    std::uint32_t height;
    std::uint32_t cursor;
  };

  std::uint32_t size_;
  std::uint32_t padding_;
  std::uint32_t nextY_{0};
  std::vector<Shelf> shelves_;
};
}
