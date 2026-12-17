#pragma once

#include "app/frame-packet.hxx"
#include "base/memory/arena.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::app
{
struct SnapshotDesc
{
  memory::Arena& arena;
  const render::DisplayList& list;
  std::span<const render::PixelRect> repaint;
  std::uint32_t width;
  std::uint32_t height;
};

Result<FramePacket> snapshotInto(SnapshotDesc desc);
void loadList(render::DisplayList& list, const FramePacket& packet);
}
