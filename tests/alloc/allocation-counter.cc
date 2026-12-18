#include "allocation-counter.hxx"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <cstdio>
#if defined(__APPLE__) || defined(NACAR_DIAG_LINUX)
#include <dlfcn.h>
#include <execinfo.h>
#endif

namespace
{
constexpr auto HEADER_BYTES = sizeof(void*);
constexpr auto SIZE_LIMIT = std::numeric_limits<std::size_t>::max();


namespace diag
{
constexpr int DEPTH = 16;
constexpr std::size_t SITES = 8192;
struct Site
{
  void* frames[DEPTH];
  int depth;
  char kind;
};
Site sites[SITES];
std::atomic<std::size_t> siteCount{0};
std::atomic<bool> recording{false};
void capture(char kind)
{
#if defined(__APPLE__) || defined(NACAR_DIAG_LINUX)
  if (!recording.load(std::memory_order_relaxed)) {
    return;
  }
  const auto index = siteCount.fetch_add(1);
  if (index >= SITES) {
    return;
  }
  sites[index].depth = backtrace(sites[index].frames, DEPTH);
  sites[index].kind = kind;
#else
  (void)kind;
#endif
}
}

std::atomic<std::size_t>& counter()
{
  static std::atomic<std::size_t> count{0};
  return count;
}

void* countedMalloc(std::size_t size)
{
  counter().fetch_add(1, std::memory_order_relaxed);
  diag::capture('n');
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
  diag::capture('a');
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
void recordSdlSite()
{
  diag::capture('s');
}
void recordCallSites(bool on)
{
  diag::recording.store(on);
}
void printCallSites()
{
#if defined(__APPLE__) || defined(NACAR_DIAG_LINUX)
  const auto count = std::min(diag::siteCount.load(), diag::SITES);
  std::printf("DIAG call sites recorded: %zu\n", count);
  static std::size_t group[diag::SITES];
  static std::size_t groupCount[diag::SITES];
  std::size_t groups = 0;
  for (std::size_t i = 0; i < count; ++i) {
    auto found = groups;
    for (std::size_t g = 0; g < groups; ++g) {
      const auto& a = diag::sites[group[g]];
      const auto& b = diag::sites[i];
      if (a.kind == b.kind && a.depth == b.depth &&
          std::memcmp(a.frames + 2, b.frames + 2, sizeof(void*) * static_cast<std::size_t>(a.depth > 2 ? a.depth - 2 : 0)) == 0) {
        found = g;
        break;
      }
    }
    if (found == groups) {
      group[groups] = i;
      groupCount[groups] = 0;
      ++groups;
    }
    ++groupCount[found];
  }
  for (std::size_t g = 0; g < groups; ++g) {
    const auto& site = diag::sites[group[g]];
    std::printf("DIAG group %zu kind %c count %zu\n", g, site.kind, groupCount[g]);
    for (int f = 1; f < site.depth; ++f) {
      Dl_info info{};
      if (dladdr(site.frames[f], &info) != 0) {
        const char* image = info.dli_fname != nullptr ? std::strrchr(info.dli_fname, '/') : nullptr;
        const auto* base = static_cast<const char*>(info.dli_sname != nullptr ? info.dli_saddr : info.dli_fbase);
        std::printf("DIAG   #%d %s %s+%td\n", f, image != nullptr ? image + 1 : "?",
                    info.dli_sname != nullptr ? info.dli_sname : "<image>",
                    static_cast<const char*>(site.frames[f]) - base);
      }
      else {
        std::printf("DIAG   #%d %p\n", f, site.frames[f]);
      }
    }
  }
  std::fflush(stdout);
#endif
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
