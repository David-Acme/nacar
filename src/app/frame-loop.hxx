#pragma once

#include "app/frame-packet.hxx"
#include "frame/display-list-builder.hxx"
#include "platform/events.hxx"
#include "platform/platform.hxx"
#include "platform/window.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <thread>
#include <vector>

namespace nacar::app
{
struct FrameLoopDesc
{
  platform::Platform& platform;
  platform::WindowId window;
  scene::Scene& scene;
  std::function<void(std::vector<std::byte>& pixels)> beforeRaster;
};

struct LoopCounters
{
  std::uint64_t framesProduced = 0;
  std::uint64_t framesPresented = 0;
  std::uint64_t loopWakeups = 0;

  friend bool operator==(const LoopCounters&, const LoopCounters&) = default;
};

struct LoopStatus
{
  bool quitRequested = false;
};

class FrameLoop final
{
public:
  static Result<std::unique_ptr<FrameLoop>> create(FrameLoopDesc desc);

  FrameLoop(const FrameLoop&) = delete;
  FrameLoop& operator=(const FrameLoop&) = delete;
  FrameLoop(FrameLoop&&) = delete;
  FrameLoop& operator=(FrameLoop&&) = delete;
  ~FrameLoop();

  Result<LoopStatus> pump();
  Result<LoopStatus> pumpFor(std::chrono::milliseconds timeout);
  const LoopCounters& counters() const;
  bool frameInFlight() const;

private:
  struct Token
  {
    explicit Token() = default;
  };

  struct Parts
  {
    FrameLoopDesc desc;
    std::unique_ptr<FrameShared> shared;
  };

public:
  FrameLoop(Token, Parts parts);

private:
  Result<LoopStatus> tick(std::optional<std::chrono::milliseconds> timeout);
  Result<void> produceIfIdle();
  Result<void> presentFlight();
  void resizeTargets(std::uint32_t width, std::uint32_t height);

  platform::Platform& platform_;
  platform::WindowId window_;
  scene::Scene& scene_;
  std::unique_ptr<FrameShared> shared_;
  frame::DisplayListBuilder builder_;
  std::vector<render::PixelRect> repaint_;
  std::vector<platform::PixelRect> presentRects_;
  std::vector<platform::Event> events_;
  LoopCounters counters_;
  std::uint64_t sent_ = 0;
  std::size_t flight_ = 0;
  std::uint32_t width_ = 0;
  std::uint32_t height_ = 0;
  bool inFlight_ = false;
  bool fullRepaint_ = true;
  std::jthread worker_;
};
}
