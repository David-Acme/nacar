#pragma once

#include "display-list-bytes.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "frame/text-store.hxx"
#include "render-canvas.hxx"
#include "render/atlas/atlas.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::test
{
using render_test::integer;
using render_test::putColor;
using render_test::putInteger;
using render_test::putRoundedRect;
using render_test::serialize;

inline nacar::Length pointsOf(float value)
{
  return nacar::Length{.unit = nacar::LengthUnit::points, .value = value};
}

inline nacar::Style absoluteBox(nacar::Frame box)
{
  auto style = nacar::Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = pointsOf(box.x);
  style.inset.top = pointsOf(box.y);
  style.width = pointsOf(box.width);
  style.height = pointsOf(box.height);
  return style;
}

inline std::unique_ptr<frame::TextStore>
makeStore(const render::AtlasConfig& config = render::DESKTOP_ATLAS_CONFIG)
{
  auto created = frame::TextStore::create(config);
  REQUIRE(created.has_value());
  return std::move(created).value();
}

inline std::uint32_t addFont(frame::TextStore& store,
                             std::span<const std::byte> bytes)
{
  auto font = store.addFont(bytes, 0U);
  REQUIRE(font.has_value());
  return *font;
}

inline void setTextOf(frame::TextStore& store, std::uint32_t resource,
                      std::uint32_t font, float sizeDp, std::string_view text)
{
  REQUIRE(store
              .setText(frame::TextSpec{.resource = resource,
                                       .font = font,
                                       .sizeDp = sizeDp,
                                       .text = text})
              .has_value());
}

inline void bindText(scene::Scene& scene, scene::NodeHandle node,
                     frame::TextStore& store, std::uint32_t resource)
{
  REQUIRE(scene.setResource(node, resource).has_value());
  REQUIRE(scene.setMeasure(node, store.measureOf(resource)).has_value());
  REQUIRE(scene.setPaintExtent(node, store.extentOf(resource)).has_value());
}

struct GlyphBox
{
  std::int64_t left = 0;
  std::int64_t top = 0;
  std::int64_t right = 0;
  std::int64_t bottom = 0;
  std::size_t glyphs = 0;
};

inline GlyphBox glyphBoxOf(const render::DisplayList& list)
{
  auto box = GlyphBox{};
  for (const auto& mask : list.masks) {
    const auto left = static_cast<std::int64_t>(mask.x);
    const auto top = static_cast<std::int64_t>(mask.y);
    const auto right = left + static_cast<std::int64_t>(mask.width);
    const auto bottom = top + static_cast<std::int64_t>(mask.height);
    if (box.glyphs == 0U) {
      box.left = left;
      box.top = top;
      box.right = right;
      box.bottom = bottom;
    }
    else {
      box.left = std::min(box.left, left);
      box.top = std::min(box.top, top);
      box.right = std::max(box.right, right);
      box.bottom = std::max(box.bottom, bottom);
    }
    box.glyphs += 1U;
  }
  return box;
}

inline void putMask(std::string& out, const render::MaskRecord& mask)
{
  putInteger(out, integer(static_cast<std::uint64_t>(
                              static_cast<std::uint32_t>(mask.x)),
                          sizeof(std::uint32_t)));
  putInteger(out, integer(static_cast<std::uint64_t>(
                              static_cast<std::uint32_t>(mask.y)),
                          sizeof(std::uint32_t)));
  putInteger(out, integer(mask.width, sizeof(std::uint32_t)));
  putInteger(out, integer(mask.height, sizeof(std::uint32_t)));
  putInteger(out, integer(mask.stride, sizeof(std::uint64_t)));
  for (auto row = std::size_t{0}; row < mask.height; ++row) {
    for (auto column = std::size_t{0}; column < mask.width; ++column) {
      putInteger(out, integer(mask.alpha[row * mask.stride + column], 1U));
    }
  }
  putColor(out, mask.color);
  putRoundedRect(out, mask.clip);
}

inline std::string serializeList(const render::DisplayList& list)
{
  auto out = serialize(list);
  for (const auto& mask : list.masks) {
    putMask(out, mask);
  }
  return out;
}

inline constexpr auto TWIN_WIDTH = std::uint32_t{96};
inline constexpr auto TWIN_HEIGHT = std::uint32_t{40};
inline constexpr auto TWIN_VIEWPORT =
    scene::Viewport{.width = 96.0F, .height = 40.0F};

inline scene::Scene makeTwinScene()
{
  auto created = scene::Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

struct TextTwin
{
  scene::Scene incremental;
  scene::Scene reference;
  std::unique_ptr<frame::TextStore> store;
  std::unique_ptr<frame::TextStore> referenceStore;
  frame::DisplayListBuilder builder;
  render_test::Canvas partial;
};

inline TextTwin
makeTextTwin(std::span<const std::byte> font,
             const render::AtlasConfig& config = render::DESKTOP_ATLAS_CONFIG)
{
  auto store = makeStore(config);
  auto referenceStore = makeStore(config);
  static_cast<void>(addFont(*store, font));
  static_cast<void>(addFont(*referenceStore, font));
  auto twin = TextTwin{
      .incremental = makeTwinScene(),
      .reference = makeTwinScene(),
      .store = std::move(store),
      .referenceStore = std::move(referenceStore),
      .builder = frame::DisplayListBuilder{},
      .partial = render_test::makeCanvas(TWIN_WIDTH, TWIN_HEIGHT),
  };
  twin.builder = frame::DisplayListBuilder{twin.store.get()};
  return twin;
}

inline void primeTextTwin(TextTwin& twin)
{
  REQUIRE(twin.incremental.update(TWIN_VIEWPORT).has_value());
  REQUIRE(twin.builder.build(twin.incremental, TWIN_VIEWPORT).has_value());
  REQUIRE(
      frame::paintFull(twin.builder.list(), render_test::targetOf(twin.partial))
          .has_value());
}

struct SyncResult
{
  std::vector<nacar::Frame> damage;
  std::string mismatch;
};

inline SyncResult syncTextTwin(TextTwin& twin)
{
  const auto damage = twin.incremental.update(TWIN_VIEWPORT);
  if (!damage.has_value()) {
    FAIL("incremental update failed: " << damage.error().definition->code << " "
                                       << damage.error().detail);
  }
  auto result = SyncResult{
      .damage = std::vector<nacar::Frame>(damage->begin(), damage->end()),
      .mismatch = {},
  };
  if (const auto built = twin.builder.build(twin.incremental, TWIN_VIEWPORT);
      !built.has_value()) {
    FAIL("incremental build failed: " << built.error().definition->code << " "
                                      << built.error().detail);
  }
  auto rects = std::vector<render::PixelRect>{};
  const auto surface = render::PixelRect{
      .x = 0,
      .y = 0,
      .width = static_cast<std::int32_t>(TWIN_WIDTH),
      .height = static_cast<std::int32_t>(TWIN_HEIGHT),
  };
  frame::repaintRects(frame::RepaintInput{.damage = *damage,
                                          .surface = surface},
                      rects);
  REQUIRE(frame::paintRegions(
              frame::RegionPaint{.list = twin.builder.list(),
                                 .target = render_test::targetOf(twin.partial),
                                 .regions = rects})
              .has_value());

  REQUIRE(twin.reference.update(TWIN_VIEWPORT).has_value());
  auto fresh = frame::DisplayListBuilder{twin.referenceStore.get()};
  REQUIRE(fresh.build(twin.reference, TWIN_VIEWPORT).has_value());
  auto full = render_test::makeCanvas(TWIN_WIDTH, TWIN_HEIGHT);
  REQUIRE(
      frame::paintFull(fresh.list(), render_test::targetOf(full)).has_value());
  if (twin.partial.pixels != full.pixels) {
    auto first = std::size_t{0};
    while (twin.partial.pixels[first] == full.pixels[first]) {
      first += 1U;
    }
    const auto pixel = first / 4U;
    result.mismatch = "partial repaint differs from the full repaint at x=" +
                      std::to_string(pixel % TWIN_WIDTH) +
                      " y=" + std::to_string(pixel / TWIN_WIDTH) +
                      " damage=" + std::to_string(result.damage.size());
  }
  else if (serializeList(twin.builder.list()) != serializeList(fresh.list())) {
    result.mismatch = "incremental display list differs from a full rebuild";
  }
  return result;
}
}
