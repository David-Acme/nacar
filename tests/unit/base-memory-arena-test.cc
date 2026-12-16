#include "base/memory/arena.hxx"
#include "base/memory/memory-errors.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::is;
using nacar::memory::Arena;
using nacar::memory::ArenaOptions;
using nacar::memory::ArenaValue;
using nacar::memory_errors::ALIGNMENT_NOT_POWER_OF_TWO;
using nacar::memory_errors::ARENA_CAPACITY;
using nacar::memory_errors::SIZE_OVERFLOW;
using nacar::memory_errors::ZERO_SIZE;

struct alignas(64) WideValue
{
  std::uint32_t value = 0;
  std::array<std::byte, 64 - sizeof(std::uint32_t)> padding{};
};

struct NoDefault
{
  explicit NoDefault(int) {}
};

static_assert(ArenaValue<std::uint64_t>);
static_assert(ArenaValue<WideValue>);
static_assert(!ArenaValue<std::string>);
static_assert(!ArenaValue<NoDefault>);

bool isAligned(void* pointer, std::size_t alignment)
{
  auto candidate = pointer;
  auto space = alignment;
  return std::align(alignment, 1, candidate, space) == pointer;
}
}

TEST_CASE("allocating a span of integers gives that many zeroed values")
{
  auto arena = Arena{};

  const auto span = arena.allocate<std::uint32_t>(4);

  REQUIRE(span.has_value());
  REQUIRE(span->size() == 4);
  for (const auto value : *span) {
    CHECK(value == 0);
  }
}

TEST_CASE("a span is aligned to the alignment of its element type")
{
  auto arena = Arena{};
  const auto skip = arena.allocate<std::uint8_t>(1);
  REQUIRE(skip.has_value());

  const auto wide = arena.allocate<WideValue>(3);

  REQUIRE(wide.has_value());
  CHECK(isAligned(wide->data(), alignof(WideValue)));
  CHECK(wide->size() == 3);
}

TEST_CASE("an aligned byte request is aligned even when the chunk is not")
{
  auto arena = Arena{};
  REQUIRE(arena.allocateBytes(1, 1).has_value());

  const auto bytes = arena.allocateBytes(8, 256);

  REQUIRE(bytes.has_value());
  CHECK(isAligned(bytes->data(), 256));
  CHECK(bytes->size() == 8);
}

TEST_CASE("separate spans do not overlap and keep their values")
{
  auto arena = Arena{};
  const auto first = arena.allocate<std::uint64_t>(4);
  const auto second = arena.allocate<std::uint64_t>(4);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  for (auto position = std::size_t{0}; position < 4; ++position) {
    (*first)[position] = 100U + position;
    (*second)[position] = 200U + position;
  }

  const auto firstEnd = first->data() + first->size();
  const auto secondEnd = second->data() + second->size();
  CHECK((firstEnd <= second->data() || secondEnd <= first->data()));
  for (auto position = std::size_t{0}; position < 4; ++position) {
    CHECK((*first)[position] == 100U + position);
    CHECK((*second)[position] == 200U + position);
  }
}

TEST_CASE("a zero-element request is rejected with memory.zero-size")
{
  auto arena = Arena{};

  const auto span = arena.allocate<std::uint32_t>(0);

  REQUIRE(!(span.has_value()));
  CHECK(is(span.error(), ZERO_SIZE));
}

TEST_CASE("a zero-byte request is rejected with memory.zero-size")
{
  auto arena = Arena{};

  const auto bytes = arena.allocateBytes(0, 8);

  REQUIRE(!(bytes.has_value()));
  CHECK(is(bytes.error(), ZERO_SIZE));
}

TEST_CASE("an element count whose byte size overflows is rejected")
{
  auto arena = Arena{};
  const auto count =
      std::numeric_limits<std::size_t>::max() / sizeof(std::uint64_t) + 1U;

  const auto span = arena.allocate<std::uint64_t>(count);

  REQUIRE(!(span.has_value()));
  CHECK(is(span.error(), SIZE_OVERFLOW));
  CHECK(arena.capacity() == 0);
}

TEST_CASE("a byte request whose alignment padding overflows is rejected")
{
  auto arena = Arena{};

  const auto bytes =
      arena.allocateBytes(std::numeric_limits<std::size_t>::max(), 16);

  REQUIRE(!(bytes.has_value()));
  CHECK(is(bytes.error(), SIZE_OVERFLOW));
}

TEST_CASE("an alignment that is not a power of two is rejected")
{
  auto arena = Arena{};

  for (const auto alignment :
       {std::size_t{0}, std::size_t{3}, std::size_t{24}}) {
    const auto bytes = arena.allocateBytes(8, alignment);
    REQUIRE(!(bytes.has_value()));
    CHECK(is(bytes.error(), ALIGNMENT_NOT_POWER_OF_TWO));
  }
  CHECK(arena.capacity() == 0);
}

TEST_CASE("a request past the maximum capacity is rejected and the arena stays "
          "usable")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 64, .maxBytes = 64}};
  REQUIRE(arena.allocateBytes(64, 1).has_value());

  const auto overflow = arena.allocateBytes(1, 1);

  REQUIRE(!(overflow.has_value()));
  CHECK(is(overflow.error(), ARENA_CAPACITY));

  arena.reset();
  CHECK(arena.allocateBytes(64, 1).has_value());
  CHECK(arena.capacity() == 64);
}

TEST_CASE(
    "a chunk that would exceed the maximum capacity is cut to the request")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 1024, .maxBytes = 100}};

  REQUIRE(arena.allocateBytes(10, 1).has_value());
  CHECK(arena.capacity() == 10);
  CHECK(arena.chunkCount() == 1);

  REQUIRE(arena.allocateBytes(90, 1).has_value());
  CHECK(arena.capacity() == 100);
  CHECK(arena.chunkCount() == 2);
}

TEST_CASE("a request larger than the chunk size gets a chunk of its own")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 16}};

  REQUIRE(arena.allocateBytes(100, 1).has_value());

  CHECK(arena.chunkCount() == 1);
  CHECK(arena.capacity() == 100);
}

TEST_CASE("a request that does not fit the open chunk moves to a new one")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 32}};
  REQUIRE(arena.allocateBytes(24, 1).has_value());

  REQUIRE(arena.allocateBytes(24, 1).has_value());

  CHECK(arena.chunkCount() == 2);
  CHECK(arena.capacity() == 64);
}

TEST_CASE("reset keeps the chunks and the next fill reuses their memory")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 128}};
  const auto first = arena.allocate<std::uint64_t>(8);
  REQUIRE(first.has_value());
  const auto firstAddress = first->data();
  for (auto position = std::size_t{0}; position < 200; ++position) {
    REQUIRE(arena.allocate<std::uint8_t>(3).has_value());
  }
  const auto chunks = arena.chunkCount();
  const auto capacity = arena.capacity();

  arena.reset();
  const auto again = arena.allocate<std::uint64_t>(8);

  REQUIRE(again.has_value());
  CHECK(again->data() == firstAddress);
  CHECK(arena.chunkCount() == chunks);
  CHECK(arena.capacity() == capacity);
}

TEST_CASE("the same request sequence after reset fills the same chunks")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 64}};
  const auto fill = [&arena] {
    auto addresses = std::vector<std::uint32_t*>{};
    for (auto position = std::size_t{0}; position < 20; ++position) {
      const auto span = arena.allocate<std::uint32_t>(5 + position % 4);
      REQUIRE(span.has_value());
      addresses.push_back(span->data());
    }
    return addresses;
  };
  const auto firstFill = fill();
  const auto chunks = arena.chunkCount();

  arena.reset();

  CHECK(fill() == firstFill);
  CHECK(arena.chunkCount() == chunks);
}

TEST_CASE("a moved arena keeps the spans it handed out valid")
{
  auto source = Arena{};
  const auto span = source.allocate<std::uint32_t>(2);
  REQUIRE(span.has_value());
  (*span)[0] = 7;
  (*span)[1] = 9;

  const auto target = std::move(source);

  CHECK((*span)[0] == 7);
  CHECK((*span)[1] == 9);
  CHECK(target.capacity() > 0);
}

TEST_CASE("a value-initialised element of a struct type is zero")
{
  auto arena = Arena{};

  const auto wide = arena.allocate<WideValue>(2);

  REQUIRE(wide.has_value());
  CHECK((*wide)[0].value == 0);
  CHECK((*wide)[1].value == 0);
}

TEST_CASE("a typed request past the maximum capacity is rejected with "
          "memory.arena-capacity")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 64, .maxBytes = 64}};
  const auto overflow = arena.allocate<std::uint64_t>(9);

  REQUIRE(!overflow.has_value());
  CHECK(is(overflow.error(), ARENA_CAPACITY));
}

TEST_CASE("a request that fails leaves an open chunk usable for later requests")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 65536, .maxBytes = 65536}};
  REQUIRE(arena.allocateBytes(1024, 8).has_value());

  const auto big = arena.allocateBytes(100000, 8);
  REQUIRE(!big.has_value());
  CHECK(is(big.error(), ARENA_CAPACITY));

  const auto after = arena.allocateBytes(1024, 8);
  CHECK(after.has_value());
  CHECK(arena.chunkCount() == 1);
  CHECK(arena.capacity() == 65536);
}

TEST_CASE(
    "a request that fails leaves earlier chunks usable for later requests")
{
  auto arena = Arena{ArenaOptions{.chunkBytes = 4096, .maxBytes = 8192}};
  REQUIRE(arena.allocateBytes(4000, 8).has_value());
  REQUIRE(arena.allocateBytes(4000, 8).has_value());
  REQUIRE(arena.chunkCount() == 2);

  const auto big = arena.allocateBytes(100000, 8);
  REQUIRE(!big.has_value());
  CHECK(is(big.error(), ARENA_CAPACITY));

  const auto after = arena.allocateBytes(90, 1);
  CHECK(after.has_value());
  CHECK(arena.chunkCount() == 2);
  CHECK(arena.capacity() == 8192);
}

TEST_CASE("a typed request whose byte size overflows is rejected with "
          "memory.size-overflow")
{
  auto arena = Arena{};
  const auto overflow = arena.allocate<std::uint64_t>(
      std::numeric_limits<std::size_t>::max() / 4);

  REQUIRE(!overflow.has_value());
  CHECK(is(overflow.error(), SIZE_OVERFLOW));
}
