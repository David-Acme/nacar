#include "app/render-worker.hxx"

#include "app/frame-packet.hxx"
#include "app/frame-snapshot.hxx"
#include "frame/frame-paint.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>

namespace nacar::app
{
namespace
{
struct RasterDesc
{
  FrameShared& shared;
  render::DisplayList& list;
  std::size_t index;
};

void rasterFrame(RasterDesc desc)
{
  const auto& [shared, list, index] = desc;
  const auto& packet = shared.packets.at(index);
  loadList(list, packet);
  if (shared.beforeRaster) {
    shared.beforeRaster(shared.targets.at(index));
  }
  auto painted = frame::paintRegions(frame::RegionPaint{
      .list = list,
      .target =
          render::Target{
              .width = packet.width,
              .height = packet.height,
              .stride = packet.stride,
              .pixels = std::span<std::byte>{shared.targets.at(index)},
          },
      .regions = packet.repaint,
  });
  if (!painted) {
    shared.rasterError = std::move(painted.error());
  }
  auto released = shared.arenas->releaseFrame(index);
  if (!released && !shared.rasterError) {
    shared.rasterError = std::move(released.error());
  }
  shared.completed.fetch_add(1U, std::memory_order_release);
  static_cast<void>(shared.waker.wake());
}
}

void runRenderWorker(FrameShared& shared)
{
  auto list = render::DisplayList{};
  auto seen = std::uint64_t{0};
  for (;;) {
    const auto bell = shared.doorbell.load(std::memory_order_acquire);
    if (bell == seen) {
      if (shared.stop.load(std::memory_order_acquire)) {
        return;
      }
      shared.doorbell.wait(bell, std::memory_order_acquire);
      continue;
    }
    seen = bell;
    for (auto index = shared.arenas->takeFrame(); index.has_value();
         index = shared.arenas->takeFrame()) {
      rasterFrame(RasterDesc{.shared = shared, .list = list, .index = *index});
    }
  }
}
}
