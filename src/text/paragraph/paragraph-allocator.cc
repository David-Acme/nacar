#include "text/paragraph/paragraph-allocator.hxx"

#include <SheenBidi/SBAllocator.h>
#include <SheenBidi/SBBase.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <new>

namespace nacar::text::detail
{
namespace
{
constexpr std::size_t SMALLEST_CLASS = 32;
constexpr std::size_t CLASS_COUNT = 12;
constexpr std::size_t LARGEST_CLASS = SMALLEST_CLASS << (CLASS_COUNT - 1);
constexpr std::size_t LARGE_CLASS = CLASS_COUNT;
constexpr std::size_t CACHE_BYTES_PER_CLASS = std::size_t{256} * 1024;

struct BlockHeader
{
  std::size_t capacity;
  std::size_t sizeClass;
};

constexpr std::size_t HEADER_SIZE = sizeof(BlockHeader);

struct ClassCache
{
  void* head = nullptr;
  std::size_t count = 0;
};

struct Counters
{
  std::atomic<std::size_t> allocations{0};
  std::atomic<std::size_t> largeAllocations{0};
  std::atomic<std::size_t> deallocations{0};
};

struct ThreadCache
{
  std::array<ClassCache, CLASS_COUNT> classes{};

  ThreadCache() = default;
  ThreadCache(const ThreadCache&) = delete;
  ThreadCache& operator=(const ThreadCache&) = delete;
  ThreadCache(ThreadCache&&) = delete;
  ThreadCache& operator=(ThreadCache&&) = delete;
  ~ThreadCache();
};

Counters& counters() noexcept
{
  static Counters value;
  return value;
}

std::atomic<SBAllocatorRef>& installedAllocator() noexcept
{
  static std::atomic<SBAllocatorRef> value{nullptr};
  return value;
}

ThreadCache& threadCache() noexcept
{
  thread_local ThreadCache cache;
  return cache;
}

bool& threadCacheRetired() noexcept
{
  thread_local bool retired = false;
  return retired;
}

std::byte* rawOf(void* pointer) noexcept
{
  return static_cast<std::byte*>(pointer) - HEADER_SIZE;
}

BlockHeader readHeader(const void* pointer) noexcept
{
  auto header = BlockHeader{};
  std::memcpy(&header, static_cast<const std::byte*>(pointer) - HEADER_SIZE,
              HEADER_SIZE);
  return header;
}

void writeHeader(void* pointer, BlockHeader header) noexcept
{
  std::memcpy(rawOf(pointer), &header, HEADER_SIZE);
}

void* nextOf(const void* node) noexcept
{
  void* next = nullptr;
  std::memcpy(static_cast<void*>(&next), node, sizeof next);
  return next;
}

void setNext(void* node, const void* next) noexcept
{
  std::memcpy(node, static_cast<const void*>(&next), sizeof next);
}

std::size_t classOf(std::size_t size) noexcept
{
  if (size > LARGEST_CLASS) {
    return LARGE_CLASS;
  }
  auto sizeClass = std::size_t{0};
  auto capacity = SMALLEST_CLASS;
  while (capacity < size) {
    capacity *= 2;
    ++sizeClass;
  }
  return sizeClass;
}

std::size_t capacityOf(std::size_t sizeClass, std::size_t size) noexcept
{
  return sizeClass == LARGE_CLASS ? size : SMALLEST_CLASS << sizeClass;
}

std::size_t cacheLimitOf(std::size_t sizeClass) noexcept
{
  if (sizeClass == LARGE_CLASS) {
    return 0;
  }
  return std::max<std::size_t>(1, CACHE_BYTES_PER_CLASS /
                                      (SMALLEST_CLASS << sizeClass));
}

ThreadCache::~ThreadCache()
{
  for (auto& cache : classes) {
    while (cache.head != nullptr) {
      auto* node = cache.head;
      cache.head = nextOf(node);
      ::operator delete(rawOf(node));
      counters().deallocations.fetch_add(1, std::memory_order_relaxed);
    }
  }
  threadCacheRetired() = true;
}

void* allocateBlock(std::size_t size) noexcept
{
  const auto sizeClass = classOf(size);
  if (sizeClass != LARGE_CLASS && !threadCacheRetired()) {
    auto& cache = threadCache().classes.at(sizeClass);
    if (cache.head != nullptr) {
      auto* node = cache.head;
      cache.head = nextOf(node);
      --cache.count;
      return node;
    }
  }
  const auto capacity = capacityOf(sizeClass, size);
  auto* raw = static_cast<std::byte*>(
      ::operator new(HEADER_SIZE + capacity, std::nothrow));
  if (raw == nullptr) {
    return nullptr;
  }
  counters().allocations.fetch_add(1, std::memory_order_relaxed);
  if (sizeClass == LARGE_CLASS) {
    counters().largeAllocations.fetch_add(1, std::memory_order_relaxed);
  }
  auto* pointer = raw + HEADER_SIZE;
  writeHeader(pointer,
              BlockHeader{.capacity = capacity, .sizeClass = sizeClass});
  return pointer;
}

void releaseBlock(void* pointer) noexcept
{
  if (pointer == nullptr) {
    return;
  }
  const auto sizeClass = readHeader(pointer).sizeClass;
  if (sizeClass != LARGE_CLASS && !threadCacheRetired()) {
    auto& cache = threadCache().classes.at(sizeClass);
    if (cache.count < cacheLimitOf(sizeClass)) {
      setNext(pointer, cache.head);
      cache.head = pointer;
      ++cache.count;
      return;
    }
  }
  ::operator delete(rawOf(pointer));
  counters().deallocations.fetch_add(1, std::memory_order_relaxed);
}

void* reallocateBlock(void* pointer, std::size_t size) noexcept
{
  if (pointer == nullptr) {
    return allocateBlock(size);
  }
  const auto copied = std::min(readHeader(pointer).capacity, size);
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
    const auto allocator = SBAllocatorCreate(&protocol, nullptr);
    if (allocator == nullptr) {
      return false;
    }
    installedAllocator().store(allocator, std::memory_order_release);
    SBAllocatorSetDefault(allocator);
    return true;
  }();
  return installed;
}

bool sheenBidiAllocatorInstalled() noexcept
{
  const auto ours = installedAllocator().load(std::memory_order_acquire);
  return ours != nullptr && SBAllocatorGetDefault() == ours;
}

PoolStats poolStats() noexcept
{
  return PoolStats{.systemAllocations =
                       counters().allocations.load(std::memory_order_relaxed),
                   .systemDeallocations =
                       counters().deallocations.load(std::memory_order_relaxed),
                   .largeAllocations = counters().largeAllocations.load(
                       std::memory_order_relaxed)};
}

CacheStats cacheStats() noexcept
{
  auto stats = CacheStats{};
  if (threadCacheRetired()) {
    return stats;
  }
  for (auto sizeClass = std::size_t{0}; sizeClass < CLASS_COUNT; ++sizeClass) {
    const auto& cache = threadCache().classes.at(sizeClass);
    stats.blocks += cache.count;
    stats.bytes += cache.count * (SMALLEST_CLASS << sizeClass);
  }
  return stats;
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
