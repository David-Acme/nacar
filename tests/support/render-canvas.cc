#include "render-canvas.hxx"

#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <vector>

namespace nacar::render_test
{
namespace
{
constexpr std::size_t RGBA_BYTES = 4;
constexpr std::uint32_t MAX_LEVEL = 255;

std::byte levelOf(std::uint32_t value)
{
  return static_cast<std::byte>(value);
}
}

Canvas makeCanvas(std::uint32_t width, std::uint32_t height)
{
  auto canvas = Canvas{.width = width, .height = height, .pixels = {}};
  canvas.pixels.resize(static_cast<std::size_t>(width) *
                       static_cast<std::size_t>(height) * RGBA_BYTES);
  for (auto y = std::uint32_t{0}; y < height; ++y) {
    for (auto x = std::uint32_t{0}; x < width; ++x) {
      const auto alpha = (x * 37U + y * 11U) % (MAX_LEVEL + 1U);
      const auto offset =
          (static_cast<std::size_t>(y) * width + x) * RGBA_BYTES;
      canvas.pixels[offset + 0] = levelOf((x * 5U + y * 3U) % (alpha + 1U));
      canvas.pixels[offset + 1] = levelOf((x * 7U + y) % (alpha + 1U));
      canvas.pixels[offset + 2] = levelOf((x + y * 9U) % (alpha + 1U));
      canvas.pixels[offset + 3] = levelOf(alpha);
    }
  }
  return canvas;
}

render::Target targetOf(Canvas& canvas)
{
  return render::Target{
      .width = canvas.width,
      .height = canvas.height,
      .stride = static_cast<std::size_t>(canvas.width) * RGBA_BYTES,
      .pixels = canvas.pixels,
  };
}

std::array<std::uint8_t, 4> pixelAt(const Canvas& canvas, std::uint32_t x,
                                    std::uint32_t y)
{
  const auto offset =
      (static_cast<std::size_t>(y) * canvas.width + x) * RGBA_BYTES;
  return std::array<std::uint8_t, 4>{
      std::to_integer<std::uint8_t>(canvas.pixels[offset + 0]),
      std::to_integer<std::uint8_t>(canvas.pixels[offset + 1]),
      std::to_integer<std::uint8_t>(canvas.pixels[offset + 2]),
      std::to_integer<std::uint8_t>(canvas.pixels[offset + 3]),
  };
}

render::RoundedRect wholeCanvas(std::uint32_t width, std::uint32_t height)
{
  return render::RoundedRect{
      .box = render::Box{.x = 0,
                         .y = 0,
                         .width = static_cast<float>(width),
                         .height = static_cast<float>(height)},
      .radii = render::Radii{},
  };
}

render::RoundedRect everything()
{
  return render::RoundedRect{
      .box = render::Box{.x = -1000, .y = -1000, .width = 3000, .height = 3000},
      .radii = render::Radii{},
  };
}

render::RectRecord solidRect(render::Box box, render::Color fill,
                             render::RoundedRect clip)
{
  return render::RectRecord{
      .shape = render::RoundedRect{.box = box, .radii = render::Radii{}},
      .fill = render::Fill{.color = fill, .gradient = std::nullopt},
      .borderWidth = 0,
      .borderColor = render::Color{},
      .clip = clip,
  };
}

void addRect(render::DisplayList& list, render::RectRecord rect)
{
  list.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::rect,
      .index = static_cast<std::uint32_t>(list.rects.size()),
  });
  list.rects.push_back(rect);
}

void addShadow(render::DisplayList& list, render::ShadowRecord shadow)
{
  list.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::shadow,
      .index = static_cast<std::uint32_t>(list.shadows.size()),
  });
  list.shadows.push_back(shadow);
}

void addMask(render::DisplayList& list, render::MaskRecord mask)
{
  list.order.push_back(render::PrimitiveRef{
      .kind = render::PrimitiveKind::mask,
      .index = static_cast<std::uint32_t>(list.masks.size()),
  });
  list.masks.push_back(mask);
}

render::Color color(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                    std::uint8_t alpha)
{
  return render::Color{
      .red = red,
      .green = green,
      .blue = blue,
      .alpha = alpha,
  };
}

Result<void> paintWhole(const render::DisplayList& list, Canvas& canvas)
{
  const auto damage = std::array<render::PixelRect, 1>{render::PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(canvas.width),
      .height = static_cast<std::int32_t>(canvas.height),
  }};
  return render::paint(render::PaintRequest{
      .list = list,
      .target = targetOf(canvas),
      .damage = damage,
  });
}
}
