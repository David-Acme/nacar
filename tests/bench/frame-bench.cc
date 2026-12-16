#include "frame/display-list-builder.hxx"
#include "frame/frame-paint.hxx"
#include "frame/repaint-rects.hxx"
#include "render/display-list.hxx"
#include "render/paint.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <optional>
#include <ratio>
#include <sstream>
#include <string>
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
constexpr auto CELL_COLUMNS = std::size_t{100};
constexpr auto CELL_WIDTH = 19.0F;
constexpr auto CELL_HEIGHT = 10.0F;
constexpr auto NODE_WIDTH = 12.0F;
constexpr auto NODE_HEIGHT = 6.0F;
constexpr auto RESIZE_BASE = 13.0F;
constexpr auto RESIZE_STEPS = std::size_t{7};
constexpr auto CHANGED_NODES = std::size_t{100};

Length points(float value)
{
  return Length{.unit = LengthUnit::points, .value = value};
}

Style boxStyle(nacar::Frame box)
{
  auto style = Style{};
  style.positionType = nacar::PositionType::absolute;
  style.inset.left = points(box.x);
  style.inset.top = points(box.y);
  style.width = points(box.width);
  style.height = points(box.height);
  return style;
}

nacar::Frame cellOf(std::size_t index)
{
  return nacar::Frame{
      .x = static_cast<float>(index % CELL_COLUMNS) * CELL_WIDTH,
      .y = static_cast<float>((index / CELL_COLUMNS) % CELL_COLUMNS) *
           CELL_HEIGHT,
      .width = NODE_WIDTH,
      .height = NODE_HEIGHT,
  };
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
    static_cast<void>(built.scene.setStyle(*node, boxStyle(cellOf(index))));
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

namespace
{
struct Times
{
  double update = 0.0;
  double damage = 0.0;
  double build = 0.0;
  double raster = 0.0;
};

struct Samples
{
  std::vector<double> update;
  std::vector<double> damage;
  std::vector<double> build;
  std::vector<double> raster;
  std::vector<double> budget;
  std::vector<double> total;
};

struct Scenario
{
  std::string name;
  Samples samples;
  std::size_t displayListBytes = 0;
};

struct Context
{
  Scene& scene;
  DisplayListBuilder& builder;
  std::vector<PixelRect>& rects;
  PixelRect surface;
  bool ok = true;
};

void record(Samples& samples, const Times& times)
{
  samples.update.push_back(times.update);
  samples.damage.push_back(times.damage);
  samples.build.push_back(times.build);
  samples.raster.push_back(times.raster);
  samples.budget.push_back(times.update + times.damage + times.build);
  samples.total.push_back(times.update + times.damage + times.build +
                          times.raster);
}

template <typename Raster>
Times timedFrame(Context& context, Raster raster)
{
  auto times = Times{};
  auto damage = std::optional<decltype(context.scene.update(VIEWPORT))>{};
  times.update = elapsedNanoseconds(
      [&] { damage.emplace(context.scene.update(VIEWPORT)); });
  times.damage = elapsedNanoseconds([&] {
    if (!damage->has_value()) {
      context.ok = false;
      return;
    }
    nacar::frame::repaintRects(RepaintInput{.damage = **damage,
                                            .surface = context.surface},
                               context.rects);
  });
  times.build = elapsedNanoseconds([&] {
    context.ok = context.ok &&
                 context.builder.build(context.scene, VIEWPORT).has_value();
  });
  times.raster =
      elapsedNanoseconds([&] { context.ok = context.ok && raster(); });
  return times;
}

void report(std::ostringstream& out, const Scenario& scenario)
{
  auto samples = scenario.samples;
  const auto line = [&out, &scenario](const char* stage,
                                      std::vector<double>& values) {
    out << scenario.name << "-" << stage << "-ns p50 " << median(values)
        << " p95 " << percentile95(values) << "\n";
  };
  line("update-layout", samples.update);
  line("build", samples.build);
  line("damage", samples.damage);
  line("raster", samples.raster);
  line("budget-a-b-c", samples.budget);
  line("total", samples.total);
  out << scenario.name << "-display-list-bytes " << scenario.displayListBytes
      << "\n";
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
  auto rects = std::vector<PixelRect>{};
  auto context = Context{
      .scene = scene,
      .builder = builder,
      .rects = rects,
      .surface = PixelRect{.x = 0,
                           .y = 0,
                           .width = static_cast<std::int32_t>(WIDTH),
                           .height = static_cast<std::int32_t>(HEIGHT)},
  };

  auto full =
      Scenario{.name = "full-frame", .samples = {}, .displayListBytes = 0};
  for (auto frame = std::size_t{0}; frame < FRAMES; ++frame) {
    for (const auto node : handles) {
      static_cast<void>(scene.setFill(node, colourFor(frame)));
    }
    record(full.samples, timedFrame(context, [&] {
             return nacar::frame::paintFull(builder.list(), target).has_value();
           }));
  }
  full.displayListBytes = listBytes(builder.list());

  auto colour =
      Scenario{.name = "node-colour", .samples = {}, .displayListBytes = 0};
  for (auto frame = std::size_t{0}; frame < FRAMES; ++frame) {
    static_cast<void>(scene.setFill(handles[(frame * 97U) % handles.size()],
                                    colourFor(frame)));
    record(colour.samples, timedFrame(context, [&] {
             return nacar::frame::paintRegions(RegionPaint{
                                                   .list = builder.list(),
                                                   .target = target,
                                                   .regions = rects,
                                               })
                 .has_value();
           }));
  }
  colour.displayListBytes = listBytes(builder.list());

  auto changed =
      Scenario{.name = "node-100", .samples = {}, .displayListBytes = 0};
  for (auto frame = std::size_t{0}; frame < FRAMES; ++frame) {
    for (auto step = std::size_t{0}; step < CHANGED_NODES; ++step) {
      static_cast<void>(
          scene.setFill(handles[(frame * 97U + step * 101U) % handles.size()],
                        colourFor(frame)));
    }
    record(changed.samples, timedFrame(context, [&] {
             return nacar::frame::paintRegions(RegionPaint{
                                                   .list = builder.list(),
                                                   .target = target,
                                                   .regions = rects,
                                               })
                 .has_value();
           }));
  }
  changed.displayListBytes = listBytes(builder.list());

  auto resize =
      Scenario{.name = "node-resize", .samples = {}, .displayListBytes = 0};
  for (auto frame = std::size_t{0}; frame < FRAMES; ++frame) {
    const auto index = (frame * 89U) % handles.size();
    auto box = cellOf(index);
    box.width = RESIZE_BASE + static_cast<float>(frame % RESIZE_STEPS);
    static_cast<void>(scene.setStyle(handles[index], boxStyle(box)));
    record(resize.samples, timedFrame(context, [&] {
             return nacar::frame::paintRegions(RegionPaint{
                                                   .list = builder.list(),
                                                   .target = target,
                                                   .regions = rects,
                                               })
                 .has_value();
           }));
  }
  resize.displayListBytes = listBytes(builder.list());

  if (!context.ok) {
    static_cast<void>(std::fputs("frame failed\n", stderr));
    return 1;
  }

  auto out = std::ostringstream{};
  out << "frames " << FRAMES << "\n";
  out << "canvas " << WIDTH << "x" << HEIGHT << " bytes " << pixels.size()
      << "\n";
  report(out, full);
  report(out, colour);
  report(out, changed);
  report(out, resize);
  static_cast<void>(std::fputs(out.str().c_str(), stdout));
  return 0;
}
