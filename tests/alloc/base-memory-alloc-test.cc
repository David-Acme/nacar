#include "allocation-counter.hxx"
#include "base/memory/arena.hxx"
#include "base/memory/frame-arenas.hxx"
#include "base/memory/slot-map.hxx"
#include "base/memory/spsc-channel.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace
{
constexpr auto ARENA_ALLOCATIONS = std::size_t{500};
constexpr auto CHURN_OPERATIONS = std::size_t{100000};
constexpr auto LIVE_HANDLES = std::size_t{256};
constexpr auto CHANNEL_OPERATIONS = std::size_t{100000};
constexpr auto FRAME_CYCLES = std::size_t{1000};

std::size_t allocationsSince(std::size_t before)
{
  return nacar::test::allocationCount() - before;
}
}

TEST_CASE(
    "the allocation counter sees a heap allocation it did not make itself")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::vector<std::uint64_t>(16, 1U);
  const std::uint64_t* volatile sink = block.data();

  CHECK(allocationsSince(before) >= 1);
  CHECK(block.size() == 16);
  CHECK(sink == block.data());
}

TEST_CASE("an arena reset and refill of the same size allocates nothing")
{
  auto arena =
      nacar::memory::Arena{nacar::memory::ArenaOptions{.chunkBytes = 4096}};
  const auto fill = [&arena] {
    auto failures = std::size_t{0};
    for (auto step = std::size_t{0}; step < ARENA_ALLOCATIONS; ++step) {
      const auto span = arena.allocate<std::uint32_t>(3 + step % 5);
      if (!span.has_value()) {
        ++failures;
      }
    }
    return failures;
  };
  CHECK(fill() == 0);
  arena.reset();

  const auto before = nacar::test::allocationCount();
  const auto failures = fill();
  const auto allocated = allocationsSince(before);
  arena.reset();
  const auto secondBefore = nacar::test::allocationCount();
  const auto secondFailures = fill();
  const auto secondAllocated = allocationsSince(secondBefore);

  CHECK(failures == 0);
  CHECK(allocated == 0);
  CHECK(secondFailures == 0);
  CHECK(secondAllocated == 0);
}

TEST_CASE("slot map churn after warm-up allocates nothing")
{
  auto map = nacar::memory::SlotMap<std::uint64_t>{};
  auto handles = std::array<nacar::memory::SlotHandle, LIVE_HANDLES>{};
  auto value = std::uint64_t{0};
  for (auto& handle : handles) {
    handle = map.insert(value).value();
    ++value;
  }
  for (const auto& handle : handles) {
    map.erase(handle);
  }
  for (auto& handle : handles) {
    handle = map.insert(value).value();
    ++value;
  }

  const auto before = nacar::test::allocationCount();
  auto failures = std::size_t{0};
  for (auto step = std::size_t{0}; step < CHURN_OPERATIONS; ++step) {
    auto& handle = handles.at(step % LIVE_HANDLES);
    if (!map.erase(handle)) {
      ++failures;
    }
    const auto inserted = map.insert(value);
    if (!inserted.has_value()) {
      ++failures;
    }
    else {
      handle = *inserted;
    }
    ++value;
  }
  const auto allocated = allocationsSince(before);

  CHECK(failures == 0);
  CHECK(allocated == 0);
  CHECK(map.size() == LIVE_HANDLES);
}

TEST_CASE("channel push and pop allocates nothing after creation")
{
  auto channel = nacar::memory::SpscChannel<std::uint64_t>::create(64);
  REQUIRE(channel.has_value());
  auto& queue = **channel;

  const auto before = nacar::test::allocationCount();
  auto mismatches = std::size_t{0};
  for (auto value = std::uint64_t{0}; value < CHANNEL_OPERATIONS; ++value) {
    if (!queue.tryPush(value)) {
      ++mismatches;
    }
    const auto popped = queue.tryPop();
    if (!popped.has_value() || *popped != value) {
      ++mismatches;
    }
  }
  const auto allocated = allocationsSince(before);

  CHECK(mismatches == 0);
  CHECK(allocated == 0);
}

TEST_CASE(
    "frame arena cycles allocate nothing once both arenas have their chunks")
{
  auto frames = nacar::memory::FrameArenas::create(
      nacar::memory::ArenaOptions{.chunkBytes = 1024});
  REQUIRE(frames.has_value());
  auto& pair = **frames;
  const auto cycle = [&pair] {
    const auto index = pair.beginFrame();
    if (!index.has_value()) {
      return std::size_t{1};
    }
    auto failures = std::size_t{0};
    if (!pair.arena(*index).allocate<std::uint64_t>(8).has_value()) {
      ++failures;
    }
    if (!pair.publishFrame().has_value()) {
      ++failures;
    }
    const auto taken = pair.takeFrame();
    if (!taken.has_value() || !pair.releaseFrame(*taken).has_value()) {
      ++failures;
    }
    return failures;
  };
  for (auto warmUp = std::size_t{0}; warmUp < 2; ++warmUp) {
    CHECK(cycle() == 0);
  }

  const auto before = nacar::test::allocationCount();
  auto failures = std::size_t{0};
  for (auto step = std::size_t{0}; step < FRAME_CYCLES; ++step) {
    failures += cycle();
  }
  const auto allocated = allocationsSince(before);

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE("the counter also sees an over-aligned heap allocation")
{
  struct alignas(128) OverAligned
  {
    std::uint64_t value = 0;
    std::array<std::byte, 128 - sizeof(std::uint64_t)> padding{};
  };
  const auto before = nacar::test::allocationCount();

  const auto block = std::make_unique<OverAligned>();
  const OverAligned* volatile sink = block.get();

  CHECK(block != nullptr);
  CHECK(sink == block.get());
  CHECK(allocationsSince(before) >= 1);
}

TEST_CASE(
    "an aligned request whose size overflows returns nullptr from the counter")
{
  const auto memory =
      ::operator new(std::numeric_limits<std::size_t>::max() - 4,
                     std::align_val_t{64}, std::nothrow);

  CHECK(memory == nullptr);
}
