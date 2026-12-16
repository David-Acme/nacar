#pragma once

#include <cstddef>

namespace nacar::text::detail
{
struct PoolStats
{
  std::size_t systemAllocations = 0;
  std::size_t systemDeallocations = 0;
  std::size_t largeAllocations = 0;
};

struct CacheStats
{
  std::size_t blocks = 0;
  std::size_t bytes = 0;
};

bool installSheenBidiAllocator() noexcept;
bool sheenBidiAllocatorInstalled() noexcept;
PoolStats poolStats() noexcept;
CacheStats cacheStats() noexcept;
std::size_t pooledCapacity(std::size_t size) noexcept;
std::size_t pooledCacheLimit(std::size_t size) noexcept;
void* pooledAllocate(std::size_t size) noexcept;
void* pooledReallocate(void* pointer, std::size_t size) noexcept;
void pooledRelease(void* pointer) noexcept;
}
