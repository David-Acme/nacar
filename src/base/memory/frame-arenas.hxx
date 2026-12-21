#pragma once

#include "base/memory/arena.hxx"
#include "base/memory/spsc-channel.hxx"

#include <array>
#include <cstddef>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>

namespace nacar::memory
{
inline constexpr std::size_t FRAME_ARENA_COUNT = 2;

struct FrameArenasSpec
{
  ArenaOptions options;
  std::unique_ptr<SpscChannel<std::size_t>> toConsumer;
  std::unique_ptr<SpscChannel<std::size_t>> toProducer;
};

class FrameArenas
{
public:
  static Result<std::unique_ptr<FrameArenas>> create(ArenaOptions options);

  FrameArenas(const FrameArenas&) = delete;
  FrameArenas& operator=(const FrameArenas&) = delete;
  FrameArenas(FrameArenas&&) = delete;
  FrameArenas& operator=(FrameArenas&&) = delete;
  ~FrameArenas() = default;

  Result<std::size_t> beginFrame();
  Result<void> publishFrame();

  std::optional<std::size_t> takeFrame();
  Result<void> releaseFrame(std::size_t index);

  Arena& arena(std::size_t index);
  const Arena& arena(std::size_t index) const;

private:
  struct Token
  {
    explicit Token() = default;
  };

public:
  FrameArenas(Token, FrameArenasSpec spec);

private:
  std::array<Arena, FRAME_ARENA_COUNT> arenas_;
  std::unique_ptr<SpscChannel<std::size_t>> toConsumer_;
  std::unique_ptr<SpscChannel<std::size_t>> toProducer_;
  std::optional<std::size_t> open_;
  std::array<bool, FRAME_ARENA_COUNT> held_{};
};
}
