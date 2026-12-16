#include "text/paragraph/paragraph-allocator.hxx"

#include <SheenBidi/SBAllocator.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace nacar::text::detail
{
namespace
{
constexpr std::size_t SMALLEST_CLASS = 32;
constexpr std::size_t CLASS_COUNT = 12;
constexpr std::size_t LARGEST_CLASS = SMALLEST_CLASS << (CLASS_COUNT - 1);
constexpr std::size_t CACHE_BYTES_PER_CLASS = 256 * 1024;
constexpr std::uint32_t LARGE_CLASS = 0xFFFFFFFFU;

struct alignas(16) BlockHeader
{
  std::size_t capacity;
  std::uint32_t sizeClass;
};

constexpr std::size_t HEADER_SIZE = sizeof(BlockHeader);

struct FreeNode
{
  FreeNode* next;
};

struct ThreadCache
{
  std::array<FreeNode*, CLASS_COUNT> heads{};
  std::array<std::size_t, CLASS_COUNT> counts{};

  ~ThreadCache();
};

std::atomic<std::size_t> systemAllocationCount{0};
std::atomic<std::size_t> systemDeallocationCount{0};
thread_local ThreadCache threadCache;
thread_local bool threadCacheRetired = false;
SBAllocatorRef installedAllocator = nullptr;

BlockHeader* headerOf(void* pointer) noexcept
{
  auto* bytes = static_cast<std::byte*>(pointer) - HEADER_SIZE;
  return static_cast<BlockHeader*>(static_cast<void*>(bytes));
}

std::uint32_t classOf(std::size_t size) noexcept
{
  if (size > LARGEST_CLASS) {
    return LARGE_CLASS;
  }
  auto index = std::uint32_t{0};
  auto capacity = SMALLEST_CLASS;
  while (capacity < size) {
    capacity <<= 1;
    ++index;
  }
  return index;
}

std::size_t capacityOf(std::uint32_t sizeClass, std::size_t size) noexcept
{
  return sizeClass == LARGE_CLASS ? size : SMALLEST_CLASS << sizeClass;
}

std::size_t cacheLimitOf(std::uint32_t sizeClass) noexcept
{
  if (sizeClass == LARGE_CLASS) {
    return 0;
  }
  return std::max<std::size_t>(1, CACHE_BYTES_PER_CLASS /
                                      (SMALLEST_CLASS << sizeClass));
}

ThreadCache::~ThreadCache()
{
  for (auto index = std::size_t{0}; index < CLASS_COUNT; ++index) {
    while (heads[index] != nullptr) {
      auto* node = heads[index];
      heads[index] = node->next;
      --counts[index];
      std::free(headerOf(node));
      systemDeallocationCount.fetch_add(1, std::memory_order_relaxed);
    }
  }
  threadCacheRetired = true;
}

void* allocateBlock(std::size_t size) noexcept
{
  const auto sizeClass = classOf(size);
  if (sizeClass != LARGE_CLASS && !threadCacheRetired &&
      threadCache.heads[sizeClass] != nullptr) {
    auto* node = threadCache.heads[sizeClass];
    threadCache.heads[sizeClass] = node->next;
    --threadCache.counts[sizeClass];
    return node;
  }
  const auto capacity = capacityOf(sizeClass, size);
  auto* raw = std::malloc(HEADER_SIZE + capacity);
  if (raw == nullptr) {
    return nullptr;
  }
  systemAllocationCount.fetch_add(1, std::memory_order_relaxed);
  auto* header = static_cast<BlockHeader*>(raw);
  header->capacity = capacity;
  header->sizeClass = sizeClass;
  return static_cast<std::byte*>(raw) + HEADER_SIZE;
}

void releaseBlock(void* pointer) noexcept
{
  if (pointer == nullptr) {
    return;
  }
  auto* header = headerOf(pointer);
  const auto sizeClass = header->sizeClass;
  if (sizeClass != LARGE_CLASS && !threadCacheRetired &&
      threadCache.counts[sizeClass] < cacheLimitOf(sizeClass)) {
    auto* node = static_cast<FreeNode*>(pointer);
    node->next = threadCache.heads[sizeClass];
    threadCache.heads[sizeClass] = node;
    ++threadCache.counts[sizeClass];
    return;
  }
  std::free(header);
  systemDeallocationCount.fetch_add(1, std::memory_order_relaxed);
}

void* reallocateBlock(void* pointer, std::size_t size) noexcept
{
  if (pointer == nullptr) {
    return allocateBlock(size);
  }
  const auto copied = std::min(headerOf(pointer)->capacity, size);
  auto* fresh = allocateBlock(size);
  if (fresh == nullptr) {
    return nullptr;
  }
  std::memcpy(fresh, pointer, copied);
  releaseBlock(pointer);
  return fresh;
}

void* allocateCallback(SBUInteger size, void*)
{
  return allocateBlock(static_cast<std::size_t>(size));
}

void* reallocateCallback(void* pointer, SBUInteger size, void*)
{
  return reallocateBlock(pointer, static_cast<std::size_t>(size));
}

void deallocateCallback(void* pointer, void*)
{
  releaseBlock(pointer);
}
}

bool installSheenBidiAllocator() noexcept
{
  static const bool installed = [] {
    if (SBAllocatorGetDefault() != nullptr) {
      return true;
    }
    const auto protocol =
        SBAllocatorProtocol{.allocateBlock = allocateCallback,
                            .reallocateBlock = reallocateCallback,
                            .deallocateBlock = deallocateCallback,
                            .allocateScratch = nullptr,
                            .resetScratch = nullptr,
                            .finalize = nullptr};
    installedAllocator = SBAllocatorCreate(&protocol, nullptr);
    if (installedAllocator == nullptr) {
      return false;
    }
    SBAllocatorSetDefault(installedAllocator);
    return true;
  }();
  return installed;
}

bool sheenBidiAllocatorInstalled() noexcept
{
  return installedAllocator != nullptr &&
         SBAllocatorGetDefault() == installedAllocator;
}

PoolStats poolStats() noexcept
{
  return PoolStats{.systemAllocations =
                       systemAllocationCount.load(std::memory_order_relaxed),
                   .systemDeallocations =
                       systemDeallocationCount.load(std::memory_order_relaxed)};
}

std::size_t pooledCapacity(std::size_t size) noexcept
{
  return capacityOf(classOf(size), size);
}

std::size_t pooledCacheLimit(std::size_t size) noexcept
{
  return cacheLimitOf(classOf(size));
}

void* pooledAllocate(std::size_t size) noexcept
{
  return allocateBlock(size);
}

void* pooledReallocate(void* pointer, std::size_t size) noexcept
{
  return reallocateBlock(pointer, size);
}

void pooledRelease(void* pointer) noexcept
{
  releaseBlock(pointer);
}
}
