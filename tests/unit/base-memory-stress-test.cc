#include "base/memory/arena.hxx"
#include "base/memory/frame-arenas.hxx"
#include "base/memory/spsc-channel.hxx"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <thread>

namespace
{
using nacar::memory::ArenaOptions;
using nacar::memory::FRAME_ARENA_COUNT;
using nacar::memory::FrameArenas;
using nacar::memory::SpscChannel;

constexpr auto CHANNEL_ELEMENTS = std::uint64_t{200000};
constexpr auto CHANNEL_CAPACITY = std::size_t{64};
constexpr auto FRAMES = std::uint64_t{20000};
constexpr auto WORDS_PER_FRAME = std::size_t{16};
}

TEST_CASE("a producer thread and a consumer thread pass every element in order")
{
  auto channel = SpscChannel<std::uint64_t>::create(CHANNEL_CAPACITY);
  REQUIRE(channel.has_value());
  auto& queue = **channel;
  auto inOrder = true;

  {
    const auto producer = std::jthread{[&queue] {
      for (auto value = std::uint64_t{0}; value < CHANNEL_ELEMENTS; ++value) {
        const auto element = value;
        while (!queue.tryPush(element)) {
          std::this_thread::yield();
        }
      }
    }};

    auto expected = std::uint64_t{0};
    while (expected < CHANNEL_ELEMENTS) {
      const auto popped = queue.tryPop();
      if (!popped.has_value()) {
        std::this_thread::yield();
        continue;
      }
      if (*popped != expected) {
        inOrder = false;
      }
      ++expected;
    }
  }

  CHECK(inOrder);
  CHECK(!(queue.tryPop().has_value()));
}

TEST_CASE(
    "a producer thread and a consumer thread hand frames back and forth intact")
{
  auto frames = FrameArenas::create(ArenaOptions{.chunkBytes = 1024});
  REQUIRE(frames.has_value());
  auto& pair = **frames;
  auto handOff = std::array<std::span<std::uint64_t>, FRAME_ARENA_COUNT>{};
  auto producerFailed = std::atomic<bool>{false};
  auto consumerOk = true;
  auto consumed = std::uint64_t{0};

  {
    const auto producer = std::jthread{[&pair, &handOff, &producerFailed] {
      for (auto frame = std::uint64_t{0}; frame < FRAMES; ++frame) {
        auto begun = pair.beginFrame();
        while (!begun.has_value()) {
          std::this_thread::yield();
          begun = pair.beginFrame();
        }
        const auto index = *begun;
        const auto span =
            pair.arena(index).allocate<std::uint64_t>(WORDS_PER_FRAME);
        if (!span.has_value()) {
          producerFailed = true;
          return;
        }
        for (auto word = std::size_t{0}; word < WORDS_PER_FRAME; ++word) {
          (*span)[word] = frame * 100U + word;
        }
        handOff.at(index) = *span;
        if (!pair.publishFrame().has_value()) {
          producerFailed = true;
          return;
        }
      }
    }};

    while (consumed < FRAMES && !producerFailed.load()) {
      const auto index = pair.takeFrame();
      if (!index.has_value()) {
        std::this_thread::yield();
        continue;
      }
      const auto words = handOff.at(*index);
      for (auto word = std::size_t{0}; word < words.size(); ++word) {
        if (words[word] != consumed * 100U + word) {
          consumerOk = false;
        }
      }
      if (!pair.releaseFrame(*index).has_value()) {
        consumerOk = false;
      }
      ++consumed;
    }
  }

  CHECK(!(producerFailed.load()));
  CHECK(consumerOk);
  CHECK(consumed == FRAMES);
  CHECK(!(pair.takeFrame().has_value()));
}
