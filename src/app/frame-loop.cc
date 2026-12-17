#include "app/frame-loop.hxx"

#include "app/frame-packet.hxx"
#include "app/frame-snapshot.hxx"
#include "app/render-worker.hxx"
#include "base/memory/arena.hxx"
#include "base/memory/frame-arenas.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/repaint-rects.hxx"
#include "platform/events.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <tl/expected.hpp>
#include <utility>
#include <variant>

namespace nacar::app
{
namespace
{
constexpr auto RGBA_BYTES = std::size_t{4};
constexpr auto COMPLETION_CHECK_INTERVAL = std::chrono::milliseconds{1000};

bool changesOwnSurface(const platform::Event& event, platform::WindowId window)
{
  if (const auto* resized = std::get_if<platform::WindowResized>(&event)) {
    return resized->window == window;
  }
  if (const auto* scale = std::get_if<platform::WindowScaleChanged>(&event)) {
    return scale->window == window;
  }
  if (const auto* exposed = std::get_if<platform::WindowExposed>(&event)) {
    return exposed->window == window;
  }
  return false;
}

bool requestsQuit(const platform::Event& event, platform::WindowId window)
{
  if (std::holds_alternative<platform::QuitRequested>(event)) {
    return true;
  }
  const auto* close = std::get_if<platform::WindowCloseRequested>(&event);
  return close != nullptr && close->window == window;
}
}

FrameLoop::FrameLoop(Token, Parts parts)
    : platform_{parts.desc.platform}, window_{parts.desc.window},
      scene_{parts.desc.scene}, shared_{std::move(parts.shared)}
{
  shared_->beforeRaster = std::move(parts.desc.beforeRaster);
}

Result<std::unique_ptr<FrameLoop>> FrameLoop::create(FrameLoopDesc desc)
{
  auto wakeHandle = desc.platform.waker();
  if (!wakeHandle) {
    return tl::unexpected<Error>{std::move(wakeHandle.error())};
  }
  auto arenas = memory::FrameArenas::create(memory::ArenaOptions{});
  if (!arenas) {
    return tl::unexpected<Error>{std::move(arenas.error())};
  }
  auto shared = std::make_unique<FrameShared>(std::move(*arenas), *wakeHandle);
  auto loop =
      std::make_unique<FrameLoop>(Token{}, Parts{.desc = std::move(desc),
                                                 .shared = std::move(shared)});
  auto* state = loop->shared_.get();
  loop->worker_ = std::jthread{[state] { runRenderWorker(*state); }};
  return loop;
}

FrameLoop::~FrameLoop()
{
  shared_->stop.store(true, std::memory_order_release);
  shared_->doorbell.fetch_add(1U, std::memory_order_release);
  shared_->doorbell.notify_one();
  if (worker_.joinable()) {
    worker_.join();
  }
}

const LoopCounters& FrameLoop::counters() const
{
  return counters_;
}

bool FrameLoop::frameInFlight() const
{
  return inFlight_;
}

Result<LoopStatus> FrameLoop::pump()
{
  return tick(std::nullopt);
}

Result<LoopStatus> FrameLoop::pumpFor(std::chrono::milliseconds timeout)
{
  return tick(timeout);
}

Result<LoopStatus>
FrameLoop::tick(std::optional<std::chrono::milliseconds> timeout)
{
  if (auto produced = produceIfIdle(); !produced) {
    return tl::unexpected<Error>{std::move(produced.error())};
  }
  const auto deadline =
      timeout.has_value()
          ? std::optional{std::chrono::steady_clock::now() + *timeout}
          : std::nullopt;
  for (;;) {
    auto bound = timeout;
    if (deadline.has_value()) {
      bound = std::chrono::duration_cast<std::chrono::milliseconds>(
          *deadline - std::chrono::steady_clock::now());
      bound = std::max(*bound, std::chrono::milliseconds::zero());
    }
    if (inFlight_) {
      bound = std::min(bound.value_or(COMPLETION_CHECK_INTERVAL),
                       COMPLETION_CHECK_INTERVAL);
    }
    const auto skippedBefore = platform_.skippedEventCount();
    if (!skippedBefore) {
      return tl::unexpected<Error>{skippedBefore.error()};
    }
    events_.clear();
    const auto waited = bound.has_value()
                            ? platform_.waitEvents(events_, *bound)
                            : platform_.waitEvents(events_);
    if (!waited) {
      return tl::unexpected<Error>{waited.error()};
    }
    const auto skippedAfter = platform_.skippedEventCount();
    if (!skippedAfter) {
      return tl::unexpected<Error>{skippedAfter.error()};
    }
    if (!events_.empty() || skippedAfter.value() != skippedBefore.value()) {
      counters_.loopWakeups += 1;
      break;
    }
    if (!inFlight_) {
      break;
    }
    if (shared_->completed.load(std::memory_order_acquire) == sent_) {
      break;
    }
    if (deadline.has_value() && std::chrono::steady_clock::now() >= *deadline) {
      break;
    }
  }

  auto status = LoopStatus{};
  for (const auto& event : events_) {
    if (requestsQuit(event, window_)) {
      status.quitRequested = true;
    }
    if (changesOwnSurface(event, window_)) {
      fullRepaint_ = true;
    }
  }

  if (inFlight_ &&
      shared_->completed.load(std::memory_order_acquire) == sent_) {
    inFlight_ = false;
    if (shared_->rasterError.has_value()) {
      auto error = std::move(*shared_->rasterError);
      shared_->rasterError.reset();
      return tl::unexpected<Error>{std::move(error)};
    }
    if (auto presented = presentFlight(); !presented) {
      return tl::unexpected<Error>{std::move(presented.error())};
    }
  }

  if (auto produced = produceIfIdle(); !produced) {
    return tl::unexpected<Error>{std::move(produced.error())};
  }
  return status;
}

Result<void> FrameLoop::produceIfIdle()
{
  if (inFlight_) {
    return {};
  }
  const auto metrics = platform_.windowMetrics(window_);
  if (!metrics) {
    return tl::unexpected<Error>{metrics.error()};
  }
  const auto width = static_cast<std::uint32_t>(metrics->pixelWidth);
  const auto height = static_cast<std::uint32_t>(metrics->pixelHeight);
  if (width != width_ || height != height_) {
    resizeTargets(width, height);
  }
  if (width_ == 0 || height_ == 0) {
    return {};
  }
  const auto viewport = scene::Viewport{
      .width = static_cast<float>(width),
      .height = static_cast<float>(height),
  };
  const auto damage = scene_.update(viewport);
  if (!damage) {
    return tl::unexpected<Error>{damage.error()};
  }
  const auto surface = render::PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(width),
      .height = static_cast<std::int32_t>(height),
  };
  if (fullRepaint_) {
    repaint_.assign(1U, surface);
  }
  else {
    frame::repaintRects(frame::RepaintInput{.damage = *damage,
                                            .surface = surface},
                        repaint_);
  }
  if (repaint_.empty()) {
    return {};
  }
  fullRepaint_ = false;
  if (auto built = builder_.build(scene_, viewport); !built) {
    return tl::unexpected<Error>{std::move(built.error())};
  }
  auto index = shared_->arenas->beginFrame();
  if (!index) {
    return tl::unexpected<Error>{std::move(index.error())};
  }
  auto packet = snapshotInto(SnapshotDesc{
      .arena = shared_->arenas->arena(*index),
      .list = builder_.list(),
      .repaint = repaint_,
      .width = width,
      .height = height,
  });
  if (!packet) {
    return tl::unexpected<Error>{std::move(packet.error())};
  }
  shared_->packets.at(*index) = *packet;
  if (auto published = shared_->arenas->publishFrame(); !published) {
    return tl::unexpected<Error>{std::move(published.error())};
  }
  flight_ = *index;
  sent_ += 1U;
  inFlight_ = true;
  counters_.framesProduced += 1;
  shared_->doorbell.fetch_add(1U, std::memory_order_release);
  shared_->doorbell.notify_one();
  return {};
}

Result<void> FrameLoop::presentFlight()
{
  const auto& packet = shared_->packets.at(flight_);
  const auto metrics = platform_.windowMetrics(window_);
  if (!metrics) {
    return tl::unexpected<Error>{metrics.error()};
  }
  if (std::cmp_not_equal(metrics->pixelWidth, packet.width) ||
      std::cmp_not_equal(metrics->pixelHeight, packet.height)) {
    fullRepaint_ = true;
    return {};
  }
  presentRects_.clear();
  for (const auto& rect : packet.repaint) {
    presentRects_.push_back(platform::PixelRect{
        .x = rect.x,
        .y = rect.y,
        .width = rect.width,
        .height = rect.height,
    });
  }
  const auto view = platform::PixelView{
      .pixels = std::span<const std::byte>{shared_->targets.at(flight_)},
      .width = static_cast<std::int32_t>(packet.width),
      .height = static_cast<std::int32_t>(packet.height),
      .stride = packet.stride,
  };
  if (auto presented = platform_.present(platform::PresentDesc{
          .window = window_,
          .view = view,
          .rects = presentRects_,
      });
      !presented) {
    return tl::unexpected<Error>{std::move(presented.error())};
  }
  counters_.framesPresented += 1;
  return {};
}

void FrameLoop::resizeTargets(std::uint32_t width, std::uint32_t height)
{
  width_ = width;
  height_ = height;
  const auto bytes = static_cast<std::size_t>(width) * RGBA_BYTES * height;
  for (auto& target : shared_->targets) {
    target.assign(bytes, std::byte{0});
  }
  fullRepaint_ = true;
}
}
