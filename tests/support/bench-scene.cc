#include "bench-scene.hxx"

#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <cstddef>
#include <nacar/layout/style.hxx>
#include <utility>
#include <vector>

namespace nacar::test_support
{
namespace
{
using nacar::Length;
using nacar::LengthUnit;
using nacar::scene::Color;
using nacar::scene::NodeKind;
using nacar::scene::Scene;

constexpr auto NODE_COUNT = std::size_t{10000};
constexpr auto FAN_OUT = std::size_t{5};
}

nacar::Style sizedStyle(float width, float height)
{
  auto style = nacar::Style{};
  style.width = Length{.unit = LengthUnit::points, .value = width};
  style.height = Length{.unit = LengthUnit::points, .value = height};
  return style;
}

BuiltScene buildFanOutScene()
{
  auto created = Scene::create();
  auto built = BuiltScene{.scene = std::move(*created), .handles = {}};
  built.handles.reserve(NODE_COUNT);
  for (auto index = std::size_t{0}; index < NODE_COUNT; ++index) {
    auto node = built.scene.createNode(NodeKind::rect);
    static_cast<void>(built.scene.setStyle(*node, sizedStyle(12.0F, 6.0F)));
    const auto parent = built.handles.empty() || index % FAN_OUT == 0
                            ? built.scene.root()
                            : built.handles[(index * 7) % built.handles.size()];
    static_cast<void>(built.scene.appendChild(parent, *node));
    built.handles.push_back(*node);
  }
  for (const auto node : built.handles) {
    static_cast<void>(built.scene.setFill(node, Color{.red = 1}));
  }
  static_cast<void>(built.scene.update(VIEWPORT));
  return built;
}

scene::Point queryPoint(std::size_t test)
{
  return scene::Point{.x = static_cast<float>((test * 37) % 1920U),
                      .y = static_cast<float>((test * 91) % 1080U)};
}

double median(std::vector<double>& samples)
{
  std::ranges::sort(samples);
  return samples[samples.size() / 2U];
}
}
