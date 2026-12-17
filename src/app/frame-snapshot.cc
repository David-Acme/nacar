#include "app/frame-snapshot.hxx"

#include "app/frame-packet.hxx"
#include "base/memory/arena.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"
#include "render/render-errors.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::app
{
namespace
{
constexpr std::size_t RGBA_BYTES = 4;

template <typename Value>
Result<std::span<const Value>> copyOf(memory::Arena& arena,
                                      std::span<const Value> source)
{
  if (source.empty()) {
    return std::span<const Value>{};
  }
  auto copy = arena.allocate<Value>(source.size());
  if (!copy) {
    return tl::unexpected<Error>{std::move(copy.error())};
  }
  std::ranges::copy(source, copy->begin());
  return std::span<const Value>{*copy};
}

Result<std::span<const render::MaskRecord>>
copyMasks(memory::Arena& arena, std::span<const render::MaskRecord> masks)
{
  if (masks.empty()) {
    return std::span<const render::MaskRecord>{};
  }
  auto copy = arena.allocate<render::MaskRecord>(masks.size());
  if (!copy) {
    return tl::unexpected<Error>{std::move(copy.error())};
  }
  for (auto index = std::size_t{0}; index < masks.size(); ++index) {
    const auto& mask = masks[index];
    (*copy)[index] = mask;
    if (mask.width == 0 || mask.height == 0) {
      continue;
    }
    const auto width = static_cast<std::size_t>(mask.width);
    const auto height = static_cast<std::size_t>(mask.height);
    if (mask.stride < width || mask.alpha.size() < width ||
        (mask.alpha.size() - width) / mask.stride < height - 1U) {
      return fail(render_errors::INVALID_MASK);
    }
    auto bytes = arena.allocate<std::uint8_t>(width * height);
    if (!bytes) {
      return tl::unexpected<Error>{std::move(bytes.error())};
    }
    for (auto row = std::size_t{0}; row < height; ++row) {
      std::ranges::copy(mask.alpha.subspan(row * mask.stride, width),
                        bytes->begin() +
                            static_cast<std::ptrdiff_t>(row * width));
    }
    (*copy)[index].alpha = std::span<const std::uint8_t>{*bytes};
    (*copy)[index].stride = width;
  }
  return std::span<const render::MaskRecord>{*copy};
}
}

Result<FramePacket> snapshotInto(SnapshotDesc desc)
{
  const auto& [arena, list, repaint, width, height] = desc;
  auto packet = FramePacket{};
  packet.width = width;
  packet.height = height;
  packet.stride = static_cast<std::size_t>(width) * RGBA_BYTES;
  auto order = copyOf<render::PrimitiveRef>(arena, list.order);
  if (!order) {
    return tl::unexpected<Error>{std::move(order.error())};
  }
  packet.order = *order;
  auto rects = copyOf<render::RectRecord>(arena, list.rects);
  if (!rects) {
    return tl::unexpected<Error>{std::move(rects.error())};
  }
  packet.rects = *rects;
  auto shadows = copyOf<render::ShadowRecord>(arena, list.shadows);
  if (!shadows) {
    return tl::unexpected<Error>{std::move(shadows.error())};
  }
  packet.shadows = *shadows;
  auto masks = copyMasks(arena, list.masks);
  if (!masks) {
    return tl::unexpected<Error>{std::move(masks.error())};
  }
  packet.masks = *masks;
  auto stops = copyOf<render::GradientStop>(arena, list.stops);
  if (!stops) {
    return tl::unexpected<Error>{std::move(stops.error())};
  }
  packet.stops = *stops;
  auto regions = copyOf<render::PixelRect>(arena, repaint);
  if (!regions) {
    return tl::unexpected<Error>{std::move(regions.error())};
  }
  packet.repaint = *regions;
  return packet;
}

void loadList(render::DisplayList& list, const FramePacket& packet)
{
  list.order.assign(packet.order.begin(), packet.order.end());
  list.rects.assign(packet.rects.begin(), packet.rects.end());
  list.shadows.assign(packet.shadows.begin(), packet.shadows.end());
  list.masks.assign(packet.masks.begin(), packet.masks.end());
  list.stops.assign(packet.stops.begin(), packet.stops.end());
}
}
