#include "base/memory/arena.hxx"

#include "base/memory/memory-errors.hxx"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <limits>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::memory
{
Arena::Arena(ArenaOptions options) : options_{options} {}

Result<std::span<std::byte>> Arena::allocateBytes(std::size_t size,
                                                  std::size_t alignment)
{
  auto raw = allocateRaw(size, alignment);
  if (!raw) {
    return tl::unexpected<Error>{std::move(raw.error())};
  }
  return std::span<std::byte>{static_cast<std::byte*>(*raw), size};
}

Result<void*> Arena::allocateRaw(std::size_t size, std::size_t alignment)
{
  if (size == 0) {
    return fail(memory_errors::ZERO_SIZE);
  }
  if (!std::has_single_bit(alignment)) {
    return fail(memory_errors::ALIGNMENT_NOT_POWER_OF_TWO);
  }
  const auto padding = alignment - 1U;
  if (size > std::numeric_limits<std::size_t>::max() - padding) {
    return fail(memory_errors::SIZE_OVERFLOW);
  }
  const auto needed = size + padding;

  const auto searchStart = current_;
  for (; current_ < chunks_.size(); ++current_) {
    if (void* const pointer = carve(CarveSpec{.chunk = chunks_[current_],
                                              .size = size,
                                              .alignment = alignment});
        pointer != nullptr) {
      return pointer;
    }
  }

  const auto remaining = options_.maxBytes - capacity_;
  if (needed > remaining) {
    current_ = searchStart;
    return fail(memory_errors::ARENA_CAPACITY);
  }
  auto chunkSize = std::max(options_.chunkBytes, needed);
  if (chunkSize > remaining) {
    chunkSize = needed;
  }
  chunks_.push_back(
      Chunk{.bytes = std::vector<std::byte>(chunkSize), .used = 0});
  capacity_ += chunkSize;
  current_ = chunks_.size() - 1U;
  return carve(
      CarveSpec{.chunk = chunks_.back(), .size = size, .alignment = alignment});
}

void Arena::reset() noexcept
{
  for (auto& chunk : chunks_) {
    chunk.used = 0;
  }
  current_ = 0;
}

std::size_t Arena::capacity() const noexcept
{
  return capacity_;
}

std::size_t Arena::chunkCount() const noexcept
{
  return chunks_.size();
}

void* Arena::carve(CarveSpec spec)
{
  const auto available = spec.chunk.bytes.size() - spec.chunk.used;
  void* pointer = spec.chunk.bytes.data() + spec.chunk.used;
  auto space = available;
  if (std::align(spec.alignment, spec.size, pointer, space) == nullptr) {
    return nullptr;
  }
  const auto offset = static_cast<std::size_t>(
      static_cast<std::byte*>(pointer) - spec.chunk.bytes.data());
  spec.chunk.used = offset + spec.size;
  return pointer;
}
}
