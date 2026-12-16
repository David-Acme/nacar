#include "text/paragraph/paragraph-allocator.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <thread>
#include <vector>

namespace
{
namespace detail = nacar::text::detail;

constexpr std::size_t SMALL_SIZE = 100;
constexpr std::size_t SMALL_CAPACITY = 128;
constexpr std::size_t SMALL_CACHE_LIMIT = 2048;
constexpr std::size_t LARGE_SIZE = 100000;

unsigned char patternAt(std::size_t index)
{
  return static_cast<unsigned char>((index * 7U + 3U) & 0xFFU);
}
}

TEST_CASE("the SheenBidi allocator is installed and stays installed")
{
  CHECK(detail::installSheenBidiAllocator());
  CHECK(detail::sheenBidiAllocatorInstalled());
  CHECK(detail::installSheenBidiAllocator());
  CHECK(detail::sheenBidiAllocatorInstalled());
}

TEST_CASE("a pooled block holds the requested size and at most twice it")
{
  CHECK(detail::pooledCapacity(1) >= 1);
  CHECK(detail::pooledCapacity(31) >= 31);
  CHECK(detail::pooledCapacity(32) == 32);
  CHECK(detail::pooledCapacity(33) == 64);
  CHECK(detail::pooledCapacity(SMALL_SIZE) == SMALL_CAPACITY);
  CHECK(detail::pooledCapacity(65536) == 65536);
  CHECK(detail::pooledCapacity(65537) == 65537);
  CHECK(detail::pooledCapacity(LARGE_SIZE) == LARGE_SIZE);
  for (const auto size : {std::size_t{32}, std::size_t{33}, std::size_t{4096},
                          std::size_t{65536}}) {
    CHECK(detail::pooledCapacity(size) >= size);
    CHECK(detail::pooledCapacity(size) < 2 * size);
  }
}

TEST_CASE("a pooled block accepts writes over its whole capacity")
{
  for (const auto size : {std::size_t{1}, std::size_t{33}, std::size_t{4096},
                          std::size_t{65536}, std::size_t{65537}}) {
    auto* block = static_cast<unsigned char*>(detail::pooledAllocate(size));
    REQUIRE(block != nullptr);
    std::fill_n(block, detail::pooledCapacity(size),
                static_cast<unsigned char>(0xAB));
    detail::pooledRelease(block);
  }
}

TEST_CASE("a released pooled block is reused without a system allocation")
{
  auto* first = detail::pooledAllocate(SMALL_SIZE);
  REQUIRE(first != nullptr);
  detail::pooledRelease(first);

  const auto before = detail::poolStats();
  auto* second = detail::pooledAllocate(SMALL_SIZE);
  REQUIRE(second != nullptr);
  CHECK(detail::poolStats().systemAllocations == before.systemAllocations);
  detail::pooledRelease(second);
}

TEST_CASE("reallocating a pooled block keeps the bytes it held")
{
  auto* block = static_cast<unsigned char*>(detail::pooledAllocate(SMALL_SIZE));
  REQUIRE(block != nullptr);
  auto expected = std::vector<unsigned char>(SMALL_CAPACITY);
  for (auto index = std::size_t{0}; index < SMALL_CAPACITY; ++index) {
    expected[index] = patternAt(index);
    block[index] = expected[index];
  }

  auto* grown =
      static_cast<unsigned char*>(detail::pooledReallocate(block, 1000));
  REQUIRE(grown != nullptr);
  CHECK(std::equal(expected.begin(), expected.end(), grown));

  auto* shrunk =
      static_cast<unsigned char*>(detail::pooledReallocate(grown, 10));
  REQUIRE(shrunk != nullptr);
  CHECK(std::equal(expected.begin(), expected.begin() + 10, shrunk));
  detail::pooledRelease(shrunk);
}

TEST_CASE("a thread keeps at most one cache limit of blocks per class")
{
  REQUIRE(detail::pooledCacheLimit(SMALL_SIZE) == SMALL_CACHE_LIMIT);
  const auto count = SMALL_CACHE_LIMIT + 4;
  auto blocks = std::vector<void*>{};
  blocks.reserve(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    blocks.push_back(detail::pooledAllocate(SMALL_SIZE));
  }

  const auto before = detail::poolStats();
  auto freedByRelease = std::size_t{0};
  std::thread([&blocks, &freedByRelease] {
    const auto start = detail::poolStats();
    for (auto* block : blocks) {
      detail::pooledRelease(block);
    }
    freedByRelease =
        detail::poolStats().systemDeallocations - start.systemDeallocations;
  }).join();
  const auto after = detail::poolStats();

  CHECK(freedByRelease == 4);
  CHECK(after.systemDeallocations - before.systemDeallocations == count);
}

TEST_CASE("blocks freed on another thread are released when that thread exits")
{
  auto blocks = std::vector<void*>{};
  for (auto index = std::size_t{0}; index < 50; ++index) {
    blocks.push_back(detail::pooledAllocate(SMALL_SIZE));
  }

  const auto before = detail::poolStats();
  std::thread([&blocks] {
    for (auto* block : blocks) {
      detail::pooledRelease(block);
    }
  }).join();
  CHECK(detail::poolStats().systemDeallocations - before.systemDeallocations ==
        50);
}

TEST_CASE("a block above the largest class goes straight back to the system")
{
  auto* block = detail::pooledAllocate(LARGE_SIZE);
  REQUIRE(block != nullptr);
  const auto before = detail::poolStats();
  detail::pooledRelease(block);
  CHECK(detail::poolStats().systemDeallocations - before.systemDeallocations ==
        1);
}
