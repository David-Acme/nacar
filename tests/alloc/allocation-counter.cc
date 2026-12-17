#include "allocation-counter.hxx"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>

namespace
{
constexpr auto HEADER_BYTES = sizeof(void*);
constexpr auto SIZE_LIMIT = std::numeric_limits<std::size_t>::max();

std::atomic<std::size_t>& counter()
{
  static std::atomic<std::size_t> count{0};
  return count;
}

void* countedMalloc(std::size_t size)
{
  counter().fetch_add(1, std::memory_order_relaxed);
  return std::malloc(size == 0 ? std::size_t{1} : size);
}

void* orAbort(void* memory)
{
  if (memory == nullptr) {
    std::abort();
  }
  return memory;
}

void* alignedMalloc(std::size_t size, std::size_t alignment)
{
  counter().fetch_add(1, std::memory_order_relaxed);
  if (alignment > SIZE_LIMIT - HEADER_BYTES ||
      size > SIZE_LIMIT - HEADER_BYTES - alignment) {
    return nullptr;
  }
  const auto total = size + alignment + HEADER_BYTES;
  void* const raw = std::malloc(total);
  if (raw == nullptr) {
    return nullptr;
  }
  void* aligned = static_cast<std::byte*>(raw) + HEADER_BYTES;
  auto space = total - HEADER_BYTES;
  if (std::align(alignment, size, aligned, space) == nullptr) {
    std::free(raw);
    return nullptr;
  }
  std::memcpy(static_cast<std::byte*>(aligned) - HEADER_BYTES,
              static_cast<const void*>(&raw), HEADER_BYTES);
  return aligned;
}

void freeAligned(void* aligned)
{
  if (aligned == nullptr) {
    return;
  }
  void* raw = nullptr;
  std::memcpy(static_cast<void*>(&raw),
              static_cast<std::byte*>(aligned) - HEADER_BYTES, HEADER_BYTES);
  std::free(raw);
}
}

namespace nacar::test
{
std::size_t allocationCount()
{
  return counter().load(std::memory_order_relaxed);
}
}

void* operator new(std::size_t size)
{
  return orAbort(countedMalloc(size));
}

void* operator new[](std::size_t size)
{
  return orAbort(countedMalloc(size));
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
  return countedMalloc(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
  return countedMalloc(size);
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
  return orAbort(alignedMalloc(size, static_cast<std::size_t>(alignment)));
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
  return orAbort(alignedMalloc(size, static_cast<std::size_t>(alignment)));
}

void* operator new(std::size_t size, std::align_val_t alignment,
                   const std::nothrow_t&) noexcept
{
  return alignedMalloc(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment,
                     const std::nothrow_t&) noexcept
{
  return alignedMalloc(size, static_cast<std::size_t>(alignment));
}

void operator delete(void* memory) noexcept
{
  std::free(memory);
}

void operator delete[](void* memory) noexcept
{
  std::free(memory);
}

void operator delete(void* memory, std::size_t) noexcept
{
  std::free(memory);
}

void operator delete[](void* memory, std::size_t) noexcept
{
  std::free(memory);
}

void operator delete(void* memory, const std::nothrow_t&) noexcept
{
  std::free(memory);
}

void operator delete[](void* memory, const std::nothrow_t&) noexcept
{
  std::free(memory);
}

void operator delete(void* memory, std::align_val_t) noexcept
{
  freeAligned(memory);
}

void operator delete[](void* memory, std::align_val_t) noexcept
{
  freeAligned(memory);
}

void operator delete(void* memory, std::size_t, std::align_val_t) noexcept
{
  freeAligned(memory);
}

void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept
{
  freeAligned(memory);
}

void operator delete(void* memory, std::align_val_t,
                     const std::nothrow_t&) noexcept
{
  freeAligned(memory);
}

void operator delete[](void* memory, std::align_val_t,
                       const std::nothrow_t&) noexcept
{
  freeAligned(memory);
}
