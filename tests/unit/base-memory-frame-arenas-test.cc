#include "base/memory/arena.hxx"
#include "base/memory/frame-arenas.hxx"
#include "base/memory/memory-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <utility>

namespace
{
using nacar::is;
using nacar::memory::ArenaOptions;
using nacar::memory::FRAME_ARENA_COUNT;
using nacar::memory::FrameArenas;
using nacar::memory_errors::FRAME_BUSY;
using nacar::memory_errors::FRAME_NOT_HELD;
using nacar::memory_errors::FRAME_NOT_OPEN;
using nacar::memory_errors::FRAME_OPEN;

std::unique_ptr<FrameArenas> framesOf()
{
  auto frames = FrameArenas::create(ArenaOptions{.chunkBytes = 256});
  REQUIRE(frames.has_value());
  return std::move(*frames);
}

std::size_t beginOrFail(FrameArenas& frames)
{
  const auto index = frames.beginFrame();
  REQUIRE(index.has_value());
  return *index;
}

void publishOrFail(FrameArenas& frames)
{
  REQUIRE(frames.publishFrame().has_value());
}

void releaseOrFail(FrameArenas& frames, std::size_t index)
{
  REQUIRE(frames.releaseFrame(index).has_value());
}

struct WriteFrameSpec
{
  FrameArenas& frames;
  std::size_t index;
  std::uint32_t first;
};

std::span<std::uint32_t> writeFrame(WriteFrameSpec spec)
{
  const auto span = spec.frames.arena(spec.index).allocate<std::uint32_t>(2);
  REQUIRE(span.has_value());
  (*span)[0] = spec.first;
  (*span)[1] = spec.first + 1U;
  return *span;
}
}

TEST_CASE("the frame pair has two arenas")
{
  CHECK(FRAME_ARENA_COUNT == 2);
}

TEST_CASE(
    "the producer can begin and publish the two frames of the pair in turn")
{
  auto frames = framesOf();

  const auto first = beginOrFail(*frames);
  publishOrFail(*frames);
  const auto second = beginOrFail(*frames);

  CHECK(first != second);
  CHECK(first < FRAME_ARENA_COUNT);
  CHECK(second < FRAME_ARENA_COUNT);
}

TEST_CASE("a frame that is still open cannot be begun again")
{
  auto frames = framesOf();
  beginOrFail(*frames);

  const auto again = frames->beginFrame();

  REQUIRE(!(again.has_value()));
  CHECK(is(again.error(), FRAME_OPEN));
}

TEST_CASE("publishing with no open frame is rejected")
{
  auto frames = framesOf();

  const auto published = frames->publishFrame();

  REQUIRE(!(published.has_value()));
  CHECK(is(published.error(), FRAME_NOT_OPEN));
}

TEST_CASE("the consumer sees no frame until one is published")
{
  auto frames = framesOf();
  CHECK(!(frames->takeFrame().has_value()));

  const auto index = beginOrFail(*frames);
  CHECK(!(frames->takeFrame().has_value()));
  publishOrFail(*frames);

  CHECK(frames->takeFrame() == std::optional<std::size_t>{index});
  CHECK(!(frames->takeFrame().has_value()));
}

TEST_CASE(
    "the producer cannot begin a frame while the consumer holds both arenas")
{
  auto frames = framesOf();
  const auto first = beginOrFail(*frames);
  publishOrFail(*frames);
  const auto second = beginOrFail(*frames);
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{first});
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{second});

  const auto busy = frames->beginFrame();

  REQUIRE(!(busy.has_value()));
  CHECK(is(busy.error(), FRAME_BUSY));
}

TEST_CASE("a released arena becomes the producer's next frame")
{
  auto frames = framesOf();
  const auto first = beginOrFail(*frames);
  publishOrFail(*frames);
  const auto second = beginOrFail(*frames);
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{first});

  releaseOrFail(*frames, first);

  CHECK(beginOrFail(*frames) == first);
  CHECK(second != first);
}

TEST_CASE("the producer fills the free arena while the consumer still reads "
          "the held one")
{
  auto frames = framesOf();
  const auto held = beginOrFail(*frames);
  const auto heldValues =
      writeFrame(WriteFrameSpec{.frames = *frames, .index = held, .first = 11});
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{held});

  const auto spare = beginOrFail(*frames);
  const auto freeValues = writeFrame(
      WriteFrameSpec{.frames = *frames, .index = spare, .first = 50});
  publishOrFail(*frames);

  CHECK(spare != held);
  CHECK(heldValues[0] == 11);
  CHECK(heldValues[1] == 12);
  CHECK(freeValues[0] == 50);
  CHECK(freeValues[1] == 51);
}

TEST_CASE("beginning a frame resets its arena so the producer refills the same "
          "memory")
{
  auto frames = framesOf();
  const auto first = beginOrFail(*frames);
  const auto span = frames->arena(first).allocate<std::uint64_t>(4);
  REQUIRE(span.has_value());
  const auto address = span->data();
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{first});
  releaseOrFail(*frames, first);
  const auto second = beginOrFail(*frames);
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{second});
  releaseOrFail(*frames, second);

  const auto again = beginOrFail(*frames);
  const auto refill = frames->arena(again).allocate<std::uint64_t>(4);

  REQUIRE(refill.has_value());
  CHECK(again == first);
  CHECK(refill->data() == address);
}

TEST_CASE("the consumer reads a frame through a const view of the pair")
{
  auto frames = framesOf();
  const auto index = beginOrFail(*frames);
  writeFrame(WriteFrameSpec{.frames = *frames, .index = index, .first = 3});
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{index});

  const auto& view = *frames;

  CHECK(view.arena(index).chunkCount() == 1);
  CHECK(view.arena(index).capacity() == 256);
}

TEST_CASE("a released arena can be taken again only after it is published")
{
  auto frames = framesOf();
  const auto index = beginOrFail(*frames);
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == std::optional<std::size_t>{index});
  CHECK(!(frames->takeFrame().has_value()));

  releaseOrFail(*frames, index);

  CHECK(!(frames->takeFrame().has_value()));
  CHECK(beginOrFail(*frames) != index);
}

TEST_CASE("releasing a frame the consumer never took is rejected")
{
  auto frames = framesOf();

  const auto released = frames->releaseFrame(0);

  REQUIRE(!released.has_value());
  CHECK(is(released.error(), FRAME_NOT_HELD));
}

TEST_CASE("releasing a frame twice is rejected the second time")
{
  auto frames = framesOf();
  const auto first = beginOrFail(*frames);
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == first);
  releaseOrFail(*frames, first);

  const auto again = frames->releaseFrame(first);

  REQUIRE(!again.has_value());
  CHECK(is(again.error(), FRAME_NOT_HELD));
}

TEST_CASE("releasing an index outside the pair is rejected without aborting")
{
  auto frames = framesOf();

  const auto past = frames->releaseFrame(FRAME_ARENA_COUNT);
  const auto huge =
      frames->releaseFrame(std::numeric_limits<std::size_t>::max());

  REQUIRE(!past.has_value());
  CHECK(is(past.error(), FRAME_NOT_HELD));
  REQUIRE(!huge.has_value());
  CHECK(is(huge.error(), FRAME_NOT_HELD));
}

TEST_CASE("holding both frames and releasing one leaves the other held")
{
  auto frames = framesOf();
  const auto first = beginOrFail(*frames);
  publishOrFail(*frames);
  const auto second = beginOrFail(*frames);
  publishOrFail(*frames);
  REQUIRE(frames->takeFrame() == first);
  REQUIRE(frames->takeFrame() == second);

  releaseOrFail(*frames, second);
  const auto again = frames->releaseFrame(second);
  REQUIRE(!again.has_value());
  CHECK(is(again.error(), FRAME_NOT_HELD));
  releaseOrFail(*frames, first);
}
