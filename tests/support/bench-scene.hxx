#pragma once

#include "scene/geometry.hxx"
#include "scene/scene.hxx"

#include <chrono>
#include <cstddef>
#include <nacar/layout/style.hxx>
#include <vector>

namespace nacar::test_support
{
struct BuiltScene
{
  scene::Scene scene;
  std::vector<scene::NodeHandle> handles;
};

constexpr auto VIEWPORT = scene::Viewport{.width = 1920.0F, .height = 1080.0F};

nacar::Style sizedStyle(float width, float height);
BuiltScene buildFanOutScene();
scene::Point queryPoint(std::size_t test);
double median(std::vector<double>& samples);

template <typename Action>
double elapsedNanoseconds(Action action)
{
  const auto start = std::chrono::steady_clock::now();
  action();
  const auto end = std::chrono::steady_clock::now();
  return std::chrono::duration<double, std::nano>(end - start).count();
}
}
