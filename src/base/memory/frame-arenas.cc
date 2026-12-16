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
FrameArenas::FrameArenas(Token, ArenaOptions options,
                         std::unique_ptr<SpscChannel<std::size_t>> toConsumer,
                         std::unique_ptr<SpscChannel<std::size_t>> toProducer)
    : arenas_{Arena{options}, Arena{options}},
      toConsumer_{std::move(toConsumer)}, toProducer_{std::move(toProducer)}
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
      std::make_unique<FrameArenas>(Token{}, options, std::move(*toConsumer),
                                    std::move(*toProducer));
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
  return toConsumer_->tryPop();
}

Result<void> FrameArenas::releaseFrame(std::size_t index)
{
  if (!toProducer_->tryPush(index)) {
    return fail(memory_errors::FRAME_QUEUE_FULL);
  }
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
