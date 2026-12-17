#pragma once

#include "frame/display-list-builder.hxx"
#include "render/display-list.hxx"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>

namespace nacar::render_test
{
struct Integer
{
  std::uint64_t value = 0;
  std::size_t bytes = 0;
};

inline Integer integer(std::uint64_t value, std::size_t bytes)
{
  return Integer{.value = value, .bytes = bytes};
}

inline void putInteger(std::string& out, const Integer& field)
{
  for (auto byte = std::size_t{0}; byte < field.bytes; ++byte) {
    out.push_back(static_cast<char>(
        static_cast<unsigned char>((field.value >> (8U * byte)) & 0xFFU)));
  }
}

inline void putFloat(std::string& out, float value)
{
  putInteger(out, integer(std::bit_cast<std::uint32_t>(value),
                          sizeof(std::uint32_t)));
}

inline void putBox(std::string& out, const render::Box& box)
{
  putFloat(out, box.x);
  putFloat(out, box.y);
  putFloat(out, box.width);
  putFloat(out, box.height);
}

inline void putRadii(std::string& out, const render::Radii& radii)
{
  putFloat(out, radii.topLeft);
  putFloat(out, radii.topRight);
  putFloat(out, radii.bottomRight);
  putFloat(out, radii.bottomLeft);
}

inline void putColor(std::string& out, const render::Color& color)
{
  putInteger(out, integer(color.red, 1U));
  putInteger(out, integer(color.green, 1U));
  putInteger(out, integer(color.blue, 1U));
  putInteger(out, integer(color.alpha, 1U));
}

inline void putRoundedRect(std::string& out, const render::RoundedRect& rect)
{
  putBox(out, rect.box);
  putRadii(out, rect.radii);
}

inline void putRect(std::string& out, const render::RectRecord& rect)
{
  putRoundedRect(out, rect.shape);
  putColor(out, rect.fill.color);
  putInteger(out, integer(rect.fill.gradient.has_value() ? 1U : 0U, 1U));
  if (rect.fill.gradient.has_value()) {
    const auto& gradient = *rect.fill.gradient;
    putInteger(out, integer(static_cast<std::uint64_t>(gradient.kind), 1U));
    putFloat(out, gradient.start.x);
    putFloat(out, gradient.start.y);
    putFloat(out, gradient.end.x);
    putFloat(out, gradient.end.y);
    putFloat(out, gradient.radius);
    putFloat(out, gradient.startTurn);
    putInteger(out, integer(gradient.firstStop, sizeof(std::uint32_t)));
    putInteger(out, integer(gradient.stopCount, sizeof(std::uint32_t)));
  }
  putFloat(out, rect.borderWidth);
  putColor(out, rect.borderColor);
  putRoundedRect(out, rect.clip);
}

inline std::string serialize(const render::DisplayList& list)
{
  auto out = std::string{};
  putInteger(out, integer(list.order.size(), sizeof(std::uint64_t)));
  for (const auto& ref : list.order) {
    putInteger(out, integer(static_cast<std::uint64_t>(ref.kind), 1U));
    putInteger(out, integer(ref.index, sizeof(std::uint32_t)));
  }
  putInteger(out, integer(list.rects.size(), sizeof(std::uint64_t)));
  for (const auto& rect : list.rects) {
    putRect(out, rect);
  }
  putInteger(out, integer(list.shadows.size(), sizeof(std::uint64_t)));
  putInteger(out, integer(list.masks.size(), sizeof(std::uint64_t)));
  putInteger(out, integer(list.stops.size(), sizeof(std::uint64_t)));
  return out;
}

inline std::string serializeCounters(const frame::BuildCounters& counters)
{
  auto out = std::string{};
  putInteger(out, integer(counters.visited, sizeof(std::uint64_t)));
  putInteger(out, integer(counters.rects, sizeof(std::uint64_t)));
  putInteger(out, integer(counters.culled, sizeof(std::uint64_t)));
  putInteger(out, integer(counters.textSkipped, sizeof(std::uint64_t)));
  putInteger(out, integer(counters.imageSkipped, sizeof(std::uint64_t)));
  return out;
}
}
