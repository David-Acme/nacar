#pragma once

#include "base/memory/memory-errors.hxx"

#include <concepts>
#include <cstddef>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <tl/expected.hpp>
#include <type_traits>
#include <utility>
#include <vector>

namespace nacar::memory
{
inline constexpr std::size_t DEFAULT_CHUNK_BYTES = std::size_t{64} * 1024U;
inline constexpr std::size_t UNLIMITED_BYTES =
    std::numeric_limits<std::size_t>::max();

struct ArenaOptions
{
  std::size_t chunkBytes = DEFAULT_CHUNK_BYTES;
  std::size_t maxBytes = UNLIMITED_BYTES;
};

template <typename Value>
concept ArenaValue = std::is_trivially_destructible_v<Value> &&
                     std::default_initializable<Value>;

class Arena
{
public:
  explicit Arena(ArenaOptions options = {});
  Arena(Arena&&) noexcept = default;
  Arena& operator=(Arena&&) noexcept = default;
  Arena(const Arena&) = delete;
  Arena& operator=(const Arena&) = delete;
  ~Arena() = default;

  template <ArenaValue Value>
  Result<std::span<Value>> allocate(std::size_t count);

  Result<std::span<std::byte>> allocateBytes(std::size_t size,
                                             std::size_t alignment);

  void reset() noexcept;
  std::size_t capacity() const noexcept;
  std::size_t chunkCount() const noexcept;

private:
  struct Chunk
  {
    std::vector<std::byte> bytes;
    std::size_t used = 0;
  };

  struct CarveSpec
  {
    Chunk& chunk;
    std::size_t size;
    std::size_t alignment;
  };

  Result<void*> allocateRaw(std::size_t size, std::size_t alignment);
  static void* carve(CarveSpec spec);

  ArenaOptions options_;
  std::vector<Chunk> chunks_;
  std::size_t current_ = 0;
  std::size_t capacity_ = 0;
};

template <ArenaValue Value>
Result<std::span<Value>> Arena::allocate(std::size_t count)
{
  if (count == 0) {
    return fail(memory_errors::ZERO_SIZE);
  }
  if (count > std::numeric_limits<std::size_t>::max() / sizeof(Value)) {
    return fail(memory_errors::SIZE_OVERFLOW);
  }
  auto raw = allocateRaw(count * sizeof(Value), alignof(Value));
  if (!raw) {
    return tl::unexpected<Error>{std::move(raw.error())};
  }
  auto* const first = static_cast<Value*>(*raw);
  std::uninitialized_value_construct_n(first, count);
  return std::span<Value>{first, count};
}
}
