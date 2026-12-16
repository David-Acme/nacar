#pragma once

#include "render/display-list.hxx"
#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <vector>

namespace nacar::frame
{
struct BuildCounters
{
  std::size_t visited = 0;
  std::size_t rects = 0;
  std::size_t culled = 0;
  std::size_t textSkipped = 0;
  std::size_t imageSkipped = 0;
};

struct Inherited
{
  float opacity = 1.0F;
  Frame clip{};
};

class DisplayListBuilder final
{
public:
  Result<void> build(const scene::Scene& scene,
                     const scene::Viewport& viewport);
  const render::DisplayList& list() const;
  const BuildCounters& counters() const;

private:
  void emit(const scene::NodeInfo& info, float opacity, const Frame& clip);

  render::DisplayList list_;
  BuildCounters counters_;
  std::vector<Inherited> ancestors_;
};
}
