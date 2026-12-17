#include "base/memory/memory-errors.hxx"
#include "base/memory/spsc-channel.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <utility>

namespace
{
using nacar::is;
using nacar::memory::CACHE_PADDING_BYTES;
using nacar::memory::SpscChannel;
using nacar::memory_errors::CHANNEL_CAPACITY;

std::unique_ptr<SpscChannel<std::uint64_t>> channelOf(std::size_t capacity)
{
  auto channel = SpscChannel<std::uint64_t>::create(capacity);
  REQUIRE(channel.has_value());
  return std::move(*channel);
}

static_assert(CACHE_PADDING_BYTES == 128);
}

TEST_CASE("a channel needs a capacity that is a power of two")
{
  for (const auto capacity :
       {std::size_t{0}, std::size_t{3}, std::size_t{6}, std::size_t{100}}) {
    const auto channel = SpscChannel<std::uint64_t>::create(capacity);
    REQUIRE(!(channel.has_value()));
    CHECK(is(channel.error(), CHANNEL_CAPACITY));
  }
}

TEST_CASE("a channel of capacity one holds one element")
{
  auto channel = channelOf(1);
  CHECK(channel->capacity() == 1);

  const auto value = std::uint64_t{7};
  CHECK(channel->tryPush(value));
  const auto second = std::uint64_t{8};
  CHECK(!(channel->tryPush(second)));

  CHECK(channel->tryPop() == std::optional<std::uint64_t>{7});
  CHECK(!(channel->tryPop().has_value()));
}

TEST_CASE("tryPop on an empty channel returns nothing and does not block")
{
  auto channel = channelOf(4);

  CHECK(!(channel->tryPop().has_value()));
  CHECK(!(channel->tryPop().has_value()));
}

TEST_CASE("a full channel refuses a push and keeps the element it refused")
{
  auto channel = channelOf(2);
  const auto first = std::uint64_t{1};
  const auto second = std::uint64_t{2};
  REQUIRE(channel->tryPush(first));
  REQUIRE(channel->tryPush(second));
  auto refused = std::uint64_t{3};

  CHECK(!(channel->tryPush(refused)));

  CHECK(refused == 3);
  CHECK(channel->tryPop() == std::optional<std::uint64_t>{1});
  CHECK(channel->tryPush(refused));
  CHECK(channel->tryPop() == std::optional<std::uint64_t>{2});
  CHECK(channel->tryPop() == std::optional<std::uint64_t>{3});
}

TEST_CASE("elements leave in the order they were pushed")
{
  auto channel = channelOf(8);

  for (auto value = std::uint64_t{0}; value < 8; ++value) {
    REQUIRE(channel->tryPush(value));
  }

  for (auto value = std::uint64_t{0}; value < 8; ++value) {
    CHECK(channel->tryPop() == std::optional<std::uint64_t>{value});
  }
}

TEST_CASE("indices wrap around the ring many times without losing order")
{
  auto channel = channelOf(4);
  auto expected = std::uint64_t{0};

  for (auto round = std::uint64_t{0}; round < 1000; ++round) {
    for (auto pushed = std::uint64_t{0}; pushed < 3; ++pushed) {
      const auto element = round * 3U + pushed;
      REQUIRE(channel->tryPush(element));
    }
    for (auto popped = std::uint64_t{0}; popped < 3; ++popped) {
      CHECK(channel->tryPop() == std::optional<std::uint64_t>{expected});
      ++expected;
    }
  }
  CHECK(!(channel->tryPop().has_value()));
}

TEST_CASE("a move-only element is pushed and popped without copying")
{
  auto channel = SpscChannel<std::unique_ptr<int>>::create(2);
  REQUIRE(channel.has_value());
  auto element = std::make_unique<int>(41);
  REQUIRE((*channel)->tryPush(std::move(element)));
  CHECK(element == nullptr);

  auto popped = (*channel)->tryPop();

  CHECK((popped.has_value() && *popped != nullptr && **popped == 41));
}

TEST_CASE("a popped element is moved out and its cell is empty for reuse")
{
  auto channel = channelOf(1);
  const auto five = std::uint64_t{5};
  const auto six = std::uint64_t{6};
  REQUIRE(channel->tryPush(five));
  REQUIRE(channel->tryPop() == std::optional<std::uint64_t>{5});

  CHECK(channel->tryPush(six));
  CHECK(channel->tryPop() == std::optional<std::uint64_t>{6});
}

TEST_CASE("the channel state is padded so each thread's block has its own "
          "128-byte line")
{
  CHECK(alignof(SpscChannel<std::uint64_t>) == CACHE_PADDING_BYTES);
  CHECK(sizeof(SpscChannel<std::uint64_t>) >= 3 * CACHE_PADDING_BYTES);
}
