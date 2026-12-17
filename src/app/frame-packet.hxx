#pragma once

#include "base/memory/frame-arenas.hxx"
#include "platform/platform.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace nacar::app
{
struct FramePacket
{
  std::span<const render::PrimitiveRef> order;
  std::span<const render::RectRecord> rects;
  std::span<const render::ShadowRecord> shadows;
  std::span<const render::MaskRecord> masks;
  std::span<const render::GradientStop> stops;
  std::span<const render::PixelRect> repaint;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::size_t stride = 0;
};

struct FrameShared
{
  FrameShared(std::unique_ptr<memory::FrameArenas> frameArenas,
              platform::Waker wakeHandle)
      : arenas{std::move(frameArenas)}, waker{wakeHandle}
  {
  }

  std::unique_ptr<memory::FrameArenas> arenas;
  std::array<FramePacket, memory::FRAME_ARENA_COUNT> packets{};
  std::array<std::vector<std::byte>, memory::FRAME_ARENA_COUNT> targets{};
  platform::Waker waker;
  std::function<void(std::vector<std::byte>& pixels)> beforeRaster;
  std::atomic<std::uint64_t> doorbell{0};
  std::atomic<bool> stop{false};
  std::atomic<std::uint64_t> completed{0};
  std::optional<Error> rasterError;
};
}
