#include "allocation-counter.hxx"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <memory>

namespace
{
std::atomic<std::size_t>& counter()
{
  static std::atomic<std::size_t> value{0};
  return value;
}

void* allocatePlain(std::size_t size)
{
  counter().fetch_add(1, std::memory_order_relaxed);
  return std::malloc(size == 0 ? 1 : size);
}

void* allocateAligned(std::size_t size, std::size_t alignment)
{
  counter().fetch_add(1, std::memory_order_relaxed);
  const auto unit = alignment > sizeof(void*) ? alignment : sizeof(void*);
  const auto total = size + unit + sizeof(void*);
  void* raw = std::malloc(total);
  if (raw == nullptr) {
    return nullptr;
  }
  void* aligned = static_cast<unsigned char*>(raw) + sizeof(void*);
  auto space = total - sizeof(void*);
  if (std::align(unit, size, aligned, space) == nullptr) {
    std::free(raw);
    return nullptr;
  }
  *(static_cast<void**>(aligned) - 1) = raw;
  return aligned;
}

void releaseAligned(void* pointer)
{
  if (pointer == nullptr) {
    return;
  }
  std::free(*(static_cast<void**>(pointer) - 1));
}

void* orAbort(void* pointer)
{
  if (pointer == nullptr) {
    std::abort();
  }
  return pointer;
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
  return orAbort(allocatePlain(size));
}

void* operator new[](std::size_t size)
{
  return orAbort(allocatePlain(size));
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
  return orAbort(allocateAligned(size, static_cast<std::size_t>(alignment)));
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
  return orAbort(allocateAligned(size, static_cast<std::size_t>(alignment)));
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
  return allocatePlain(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
  return allocatePlain(size);
}

void* operator new(std::size_t size, std::align_val_t alignment,
                   const std::nothrow_t&) noexcept
{
  return allocateAligned(size, static_cast<std::size_t>(alignment));
}

void* operator new[](std::size_t size, std::align_val_t alignment,
                     const std::nothrow_t&) noexcept
{
  return allocateAligned(size, static_cast<std::size_t>(alignment));
}

void operator delete(void* pointer) noexcept
{
  std::free(pointer);
}

void operator delete[](void* pointer) noexcept
{
  std::free(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept
{
  std::free(pointer);
}

void operator delete[](void* pointer, std::size_t) noexcept
{
  std::free(pointer);
}

void operator delete(void* pointer, std::align_val_t) noexcept
{
  releaseAligned(pointer);
}

void operator delete[](void* pointer, std::align_val_t) noexcept
{
  releaseAligned(pointer);
}

void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept
{
  releaseAligned(pointer);
}

void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept
{
  releaseAligned(pointer);
}

void operator delete(void* pointer, const std::nothrow_t&) noexcept
{
  std::free(pointer);
}

void operator delete[](void* pointer, const std::nothrow_t&) noexcept
{
  std::free(pointer);
}

void operator delete(void* pointer, std::align_val_t,
                     const std::nothrow_t&) noexcept
{
  releaseAligned(pointer);
}

void operator delete[](void* pointer, std::align_val_t,
                       const std::nothrow_t&) noexcept
{
  releaseAligned(pointer);
}
