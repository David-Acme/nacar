#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <nacar/layout/style.hxx>
#include <ratio>
#include <sstream>
#include <utility>
#include <vector>

namespace
{
using nacar::Length;
using nacar::LengthUnit;
using nacar::Style;
using nacar::frame::DisplayListBuilder;
using nacar::frame::RegionPaint;
using nacar::frame::RepaintInput;
using nacar::render::PixelRect;
using nacar::render::Target;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;

constexpr auto NODE_COUNT = std::size_t{10000};
constexpr auto FRAMES = std::size_t{101};
constexpr auto WIDTH = std::uint32_t{1920};
constexpr auto HEIGHT = std::uint32_t{1080};
constexpr auto BYTES_PER_PIXEL = std::size_t{4};
constexpr auto VIEWPORT = Viewport{.width = 1920.0F, .height = 1080.0F};

Length points(float value)
{
  return Length{.unit = LengthUnit::points, .value = value};
}

Style boxStyle(float x, float y)
{
  auto style = Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(x);
  style.inset.top = points(y);
  style.width = points(12.0F);
  style.height = points(6.0F);
  return style;
}

struct Built
{
  Scene scene;
  std::vector<NodeHandle> handles;
};

Built build()
{
  auto created = Scene::create();
  auto built = Built{.scene = std::move(*created), .handles = {}};
  built.handles.reserve(NODE_COUNT);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    auto node = built.scene.createNode(NodeKind::rect);
    const auto column = static_cast<float>(index % 100);
    const auto row = static_cast<float>((index / 100) % 100);
    static_cast<void>(
        built.scene.setStyle(*node, boxStyle(column * 19.0F, row * 10.0F)));
    static_cast<void>(built.scene.appendChild(built.scene.root(), *node));
    built.handles.push_back(*node);
  }
  static_cast<void>(built.scene.update(VIEWPORT));
  return built;
}

template <typename Action>
double elapsedNanoseconds(Action action)
{
  const auto start = std::chrono::steady_clock::now();
  action();
  const auto end = std::chrono::steady_clock::now();
  return std::chrono::duration<double, std::nano>(end - start).count();
}

double median(std::vector<double>& samples)
{
  std::ranges::sort(samples);
  return samples[samples.size() / 2U];
}

double percentile95(std::vector<double>& samples)
{
  std::ranges::sort(samples);
  return samples[(samples.size() * 95U) / 100U];
}

std::size_t listBytes(const nacar::render::DisplayList& list)
{
  return list.order.size() * sizeof(nacar::render::PrimitiveRef) +
         list.rects.size() * sizeof(nacar::render::RectRecord) +
         list.shadows.size() * sizeof(nacar::render::ShadowRecord) +
         list.masks.size() * sizeof(nacar::render::MaskRecord) +
         list.stops.size() * sizeof(nacar::render::GradientStop);
}

Color colourFor(std::size_t frame)
{
  return Color{.red = static_cast<std::uint8_t>(frame % 250U + 1U),
               .alpha = 255};
}
}

int main()
{
  auto built = build();
  auto& scene = built.scene;
  const auto& handles = built.handles;
  auto builder = DisplayListBuilder{};
  auto pixels = std::vector<std::byte>(static_cast<std::size_t>(WIDTH) *
                                       HEIGHT * BYTES_PER_PIXEL);
  const auto target = Target{.width = WIDTH,
                             .height = HEIGHT,
                             .stride = WIDTH * BYTES_PER_PIXEL,
                             .pixels = pixels};
  const auto surface = PixelRect{.x = 0,
                                 .y = 0,
                                 .width = static_cast<std::int32_t>(WIDTH),
                                 .height = static_cast<std::int32_t>(HEIGHT)};
  auto rects = std::vector<PixelRect>{};
  auto ok = true;

  auto fullTotal = std::vector<double>{};
  auto fullUpdate = std::vector<double>{};
  auto fullBuild = std::vector<double>{};
  auto fullPaint = std::vector<double>{};
  for (auto frame = std::size_t{0}; frame < FRAMES; ++frame) {
    for (const auto node : handles) {
      static_cast<void>(scene.setFill(node, colourFor(frame)));
    }
    const auto updateNs = elapsedNanoseconds(
        [&] { ok = ok && scene.update(VIEWPORT).has_value(); });
    const auto buildNs = elapsedNanoseconds(
        [&] { ok = ok && builder.build(scene, VIEWPORT).has_value(); });
    const auto paintNs = elapsedNanoseconds([&] {
      ok = ok && nacar::frame::paintFull(builder.list(), target).has_value();
    });
    fullUpdate.push_back(updateNs);
    fullBuild.push_back(buildNs);
    fullPaint.push_back(paintNs);
    fullTotal.push_back(updateNs + buildNs + paintNs);
  }
  const auto fullListBytes = listBytes(builder.list());

  auto nodeTotal = std::vector<double>{};
  auto nodeBuild = std::vector<double>{};
  auto nodePaint = std::vector<double>{};
  for (auto frame = std::size_t{0}; frame < FRAMES; ++frame) {
    static_cast<void>(scene.setFill(handles[(frame * 97U) % handles.size()],
                                    colourFor(frame)));
    const auto damageNs = elapsedNanoseconds([&] {
      const auto damage = scene.update(VIEWPORT);
      ok = ok && damage.has_value();
      if (ok) {
        nacar::frame::repaintRects(RepaintInput{.damage = *damage,
                                                .surface = surface},
                                   rects);
      }
    });
    const auto buildNs = elapsedNanoseconds(
        [&] { ok = ok && builder.build(scene, VIEWPORT).has_value(); });
    const auto paintNs = elapsedNanoseconds([&] {
      ok = ok && nacar::frame::paintRegions(RegionPaint{
                                                .list = builder.list(),
                                                .target = target,
                                                .regions = rects,
                                            })
                     .has_value();
    });
    nodeBuild.push_back(buildNs);
    nodePaint.push_back(paintNs);
    nodeTotal.push_back(damageNs + buildNs + paintNs);
  }
  const auto nodeListBytes = listBytes(builder.list());
  if (!ok) {
    static_cast<void>(std::fputs("frame failed\n", stderr));
    return 1;
  }

  auto out = std::ostringstream{};
  out << "frames " << FRAMES << "\n";
  out << "full-frame-total-ns median " << median(fullTotal) << " p95 "
      << percentile95(fullTotal) << "\n";
  out << "full-frame-update-ns median " << median(fullUpdate) << "\n";
  out << "full-frame-build-ns median " << median(fullBuild) << "\n";
  out << "full-frame-paint-ns median " << median(fullPaint) << "\n";
  out << "full-frame-display-list-bytes " << fullListBytes << "\n";
  out << "node-change-total-ns median " << median(nodeTotal) << " p95 "
      << percentile95(nodeTotal) << "\n";
  out << "node-change-build-ns median " << median(nodeBuild) << "\n";
  out << "node-change-paint-ns median " << median(nodePaint) << "\n";
  out << "node-change-display-list-bytes " << nodeListBytes << "\n";
  static_cast<void>(std::fputs(out.str().c_str(), stdout));
  return 0;
}
