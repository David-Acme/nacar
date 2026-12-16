#include "render/atlas/shelf-packer.hxx"

#include <cstdint>
#include <optional>
#include <vector>

namespace nacar::render
{
namespace
{
constexpr std::uint32_t BUCKET_STEP = 4;

std::uint32_t bucketOf(std::uint32_t height)
{
  return (height + BUCKET_STEP - 1) / BUCKET_STEP * BUCKET_STEP;
}
}

ShelfPacker::ShelfPacker(std::uint32_t size, std::uint32_t padding)
    : size_{size}, padding_{padding}, nextY_{0}, shelves_{}
{
  shelves_.reserve(size / BUCKET_STEP);
}

std::optional<PackedPosition> ShelfPacker::allocate(std::uint32_t width,
                                                    std::uint32_t height)
{
  if (width == 0 || height == 0 || width > size_ || height > size_) {
    return std::nullopt;
  }
  const auto bucket = bucketOf(height);
  for (auto& shelf : shelves_) {
    if (shelf.height == bucket && shelf.cursor + width <= size_) {
      const auto placed = PackedPosition{.x = shelf.cursor, .y = shelf.y};
      shelf.cursor += width + padding_;
      return placed;
    }
  }
  if (nextY_ + bucket > size_) {
    return std::nullopt;
  }
  const auto placed = PackedPosition{.x = 0, .y = nextY_};
  shelves_.push_back(
      Shelf{.y = nextY_, .height = bucket, .cursor = width + padding_});
  nextY_ += bucket + padding_;
  return placed;
}

void ShelfPacker::reset() noexcept
{
  shelves_.clear();
  nextY_ = 0;
}
}
