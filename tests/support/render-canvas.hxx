#pragma once

#include "render/display-list.hxx"
#include "render/paint.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::render_test
{
struct Canvas
{
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::byte> pixels;
};

Canvas makeCanvas(std::uint32_t width, std::uint32_t height);
render::Target targetOf(Canvas& canvas);
struct PixelAtSpec
{
  const Canvas& canvas;
  std::uint32_t x = 0;
  std::uint32_t y = 0;
};

std::array<std::uint8_t, 4> pixelAt(PixelAtSpec spec);
render::RoundedRect wholeCanvas(std::uint32_t width, std::uint32_t height);
render::RoundedRect everything();
render::RectRecord solidRect(render::Box box, render::Color fill,
                             render::RoundedRect clip);
void addRect(render::DisplayList& list, render::RectRecord rect);
void addShadow(render::DisplayList& list, render::ShadowRecord shadow);
void addMask(render::DisplayList& list, render::MaskRecord mask);
render::Color color(std::uint8_t red, std::uint8_t green, std::uint8_t blue,
                    std::uint8_t alpha);
Result<void> paintWhole(const render::DisplayList& list, Canvas& canvas);
}
