#pragma once

#include "base/memory/memory-errors.hxx"

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <utility>
#include <vector>

namespace nacar::memory
{
inline constexpr std::size_t CACHE_PADDING_BYTES = 128;

template <typename Element>
class SpscChannel
{
public:
  static Result<std::unique_ptr<SpscChannel>> create(std::size_t capacity)
  {
    if (!std::has_single_bit(capacity)) {
      return fail(memory_errors::CHANNEL_CAPACITY);
    }
    return std::make_unique<SpscChannel>(Token{}, capacity);
  }

  SpscChannel(const SpscChannel&) = delete;
  SpscChannel& operator=(const SpscChannel&) = delete;
  SpscChannel(SpscChannel&&) = delete;
  SpscChannel& operator=(SpscChannel&&) = delete;
  ~SpscChannel() = default;

  template <typename Value>
  bool tryPush(Value&& element)
  {
    const auto tail = tail_.load(std::memory_order_relaxed);
    if (tail - cachedHead_ == cells_.size()) {
      cachedHead_ = head_.load(std::memory_order_acquire);
      if (tail - cachedHead_ == cells_.size()) {
        return false;
      }
    }
    cells_[tail & mask_].emplace(std::forward<Value>(element));
    tail_.store(tail + 1U, std::memory_order_release);
    return true;
  }

  std::optional<Element> tryPop()
  {
    const auto head = head_.load(std::memory_order_relaxed);
    if (head == cachedTail_) {
      cachedTail_ = tail_.load(std::memory_order_acquire);
      if (head == cachedTail_) {
        return std::nullopt;
      }
    }
    auto element = std::exchange(cells_[head & mask_], std::nullopt);
    head_.store(head + 1U, std::memory_order_release);
    return element;
  }

  std::size_t capacity() const noexcept { return cells_.size(); }

private:
  struct Token
  {
    explicit Token() = default;
  };

public:
  SpscChannel(Token, std::size_t capacity)
      : mask_{capacity - 1U}, cells_(capacity)
  {
  }

private:
  std::size_t mask_;
  std::vector<std::optional<Element>> cells_;
  std::array<std::byte, CACHE_PADDING_BYTES - sizeof(std::size_t) -
                            sizeof(std::vector<std::optional<Element>>)>
      readOnlyPad_{};

  alignas(CACHE_PADDING_BYTES) std::atomic<std::size_t> head_{0};
  std::size_t cachedTail_ = 0;
  std::array<std::byte, CACHE_PADDING_BYTES - 2U * sizeof(std::size_t)>
      consumerPad_{};

  alignas(CACHE_PADDING_BYTES) std::atomic<std::size_t> tail_{0};
  std::size_t cachedHead_ = 0;
  std::array<std::byte, CACHE_PADDING_BYTES - 2U * sizeof(std::size_t)>
      producerPad_{};
};
}
