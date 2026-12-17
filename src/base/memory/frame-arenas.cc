#include "base/memory/frame-arenas.hxx"

#include "base/memory/arena.hxx"
#include "base/memory/memory-errors.hxx"
#include "base/memory/spsc-channel.hxx"

#include <cstddef>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::memory
{
FrameArenas::FrameArenas(Token, FrameArenasSpec spec)
    : arenas_{Arena{spec.options}, Arena{spec.options}},
      toConsumer_{std::move(spec.toConsumer)},
      toProducer_{std::move(spec.toProducer)}
{
}

Result<std::unique_ptr<FrameArenas>> FrameArenas::create(ArenaOptions options)
{
  auto toConsumer = SpscChannel<std::size_t>::create(FRAME_ARENA_COUNT);
  if (!toConsumer) {
    return tl::unexpected<Error>{std::move(toConsumer.error())};
  }
  auto toProducer = SpscChannel<std::size_t>::create(FRAME_ARENA_COUNT);
  if (!toProducer) {
    return tl::unexpected<Error>{std::move(toProducer.error())};
  }
  auto frames =
      std::make_unique<FrameArenas>(Token{},
                                    FrameArenasSpec{.options = options,
                                                    .toConsumer =
                                                        std::move(*toConsumer),
                                                    .toProducer = std::move(
                                                        *toProducer)});
  for (auto index = std::size_t{0}; index < FRAME_ARENA_COUNT; ++index) {
    if (!frames->toProducer_->tryPush(index)) {
      return fail(memory_errors::FRAME_QUEUE_FULL);
    }
  }
  return frames;
}

Result<std::size_t> FrameArenas::beginFrame()
{
  if (open_) {
    return fail(memory_errors::FRAME_OPEN);
  }
  const auto index = toProducer_->tryPop();
  if (!index) {
    return fail(memory_errors::FRAME_BUSY);
  }
  arenas_.at(*index).reset();
  open_ = index;
  return *index;
}

Result<void> FrameArenas::publishFrame()
{
  if (!open_) {
    return fail(memory_errors::FRAME_NOT_OPEN);
  }
  if (!toConsumer_->tryPush(*open_)) {
    return fail(memory_errors::FRAME_QUEUE_FULL);
  }
  open_.reset();
  return {};
}

std::optional<std::size_t> FrameArenas::takeFrame()
{
  const auto index = toConsumer_->tryPop();
  if (index) {
    held_.at(*index) = true;
  }
  return index;
}

Result<void> FrameArenas::releaseFrame(std::size_t index)
{
  if (index >= FRAME_ARENA_COUNT || !held_.at(index)) {
    return fail(memory_errors::FRAME_NOT_HELD);
  }
  if (!toProducer_->tryPush(index)) {
    return fail(memory_errors::FRAME_QUEUE_FULL);
  }
  held_.at(index) = false;
  return {};
}

Arena& FrameArenas::arena(std::size_t index)
{
  return arenas_.at(index);
}

const Arena& FrameArenas::arena(std::size_t index) const
{
  return arenas_.at(index);
}
}
