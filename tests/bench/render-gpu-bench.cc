#include "bench-metrics.hxx"
#include "gpu/device.hxx"
#include "gpu/rect-instance.hxx"
#include "render/display-list.hxx"
#include "render/gpu/gpu-renderer.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <ratio>
#include <sstream>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
namespace gpu = nacar::gpu;
namespace render = nacar::render;
namespace render_gpu = nacar::render_gpu;
using nacar::test_support::BenchMetric;
using nacar::test_support::peakResidentBytes;
using nacar::test_support::writeBenchMetrics;

constexpr std::uint32_t RECTS = 10000;
constexpr std::uint32_t COLUMNS = 100;
constexpr std::uint32_t WIDTH = 1280;
constexpr std::uint32_t HEIGHT = 720;
constexpr std::size_t WARM_UP_FRAMES = 10;
constexpr std::size_t MEASURED_FRAMES = 300;
constexpr std::size_t PERCENT = 100;
constexpr std::size_t P50 = 50;
constexpr std::size_t P95 = 95;
constexpr float CELL_WIDTH = 12.8F;
constexpr float CELL_HEIGHT = 7.2F;
constexpr std::string_view BUILD_UPLOAD_MODE = "build-upload";
constexpr const char* LAVAPIPE_THREADS_VARIABLE = "LP_NUM_THREADS";
constexpr const char* LAVAPIPE_SINGLE_THREAD = "0";
constexpr const char* VULKAN_DRIVER_FILES_VARIABLE = "VK_DRIVER_FILES";
constexpr const char* LAVAPIPE_ICD_DIRECTORY = "/usr/share/vulkan/icd.d";
constexpr std::string_view LAVAPIPE_ICD_PREFIX = "lvp_icd";
constexpr const char* MESA_SHADER_CACHE_VARIABLE = "MESA_SHADER_CACHE_DISABLE";

render::DisplayList sceneOf()
{
  auto list = render::DisplayList{};
  list.order.reserve(RECTS);
  list.rects.reserve(RECTS);
  const auto clip = render::RoundedRect{
      .box = render::Box{.x = 0, .y = 0, .width = WIDTH, .height = HEIGHT},
      .radii = render::Radii{},
  };
  for (auto index = std::uint32_t{0}; index < RECTS; ++index) {
    const auto column = static_cast<float>(index % COLUMNS) * CELL_WIDTH;
    const auto rowIndex = index / COLUMNS;
    const auto row = static_cast<float>(rowIndex) * CELL_HEIGHT;
    const auto bordered = index % 2U == 0U;
    list.order.push_back(render::PrimitiveRef{
        .kind = render::PrimitiveKind::rect,
        .index = index,
    });
    list.rects.push_back(render::RectRecord{
        .shape =
            render::RoundedRect{
                .box = render::Box{.x = column,
                                   .y = row,
                                   .width = 11.0F,
                                   .height = 6.0F},
                .radii = render::Radii{.topLeft = 3,
                                       .topRight = 3,
                                       .bottomRight = 3,
                                       .bottomLeft = 3},
            },
        .fill = render::Fill{.color = render::Color{.red = 51,
                                                    .green = 153,
                                                    .blue = 230,
                                                    .alpha = 204},
                             .gradient = {}},
        .borderWidth = bordered ? 1.0F : 0.0F,
        .borderColor =
            render::Color{.red = 255, .green = 255, .blue = 255, .alpha = 255},
        .clip = clip,
    });
  }
  return list;
}

double percentile(std::vector<double>& samples, std::size_t percent)
{
  std::ranges::sort(samples);
  const auto rank = samples.size() * percent / PERCENT;
  return samples[std::min(rank, samples.size() - 1U)];
}
}

#if !defined(_WIN32)
void pinLavapipe()
{
  if (std::getenv(VULKAN_DRIVER_FILES_VARIABLE) != nullptr) {
    return;
  }
  auto error = std::error_code{};
  for (const auto& entry :
       std::filesystem::directory_iterator{LAVAPIPE_ICD_DIRECTORY, error}) {
    if (entry.path().filename().string().starts_with(LAVAPIPE_ICD_PREFIX)) {
      static_cast<void>(
          setenv(VULKAN_DRIVER_FILES_VARIABLE, entry.path().c_str(), 1));
      return;
    }
  }
}
#endif

int main(int argc, char** argv)
{
  const auto buildUploadOnly =
      argc > 1 && std::string_view{argv[1]} == BUILD_UPLOAD_MODE;
#if !defined(_WIN32)
  if (buildUploadOnly) {
    pinLavapipe();
    static_cast<void>(
        setenv(LAVAPIPE_THREADS_VARIABLE, LAVAPIPE_SINGLE_THREAD, 1));
    static_cast<void>(setenv(MESA_SHADER_CACHE_VARIABLE, "true", 1));
  }
#endif
  auto device = gpu::Device::create(gpu::DeviceParameters{.validation = false});
  if (!device) {
    static_cast<void>(
        std::fputs("no GPU device for the render-gpu benchmark\n", stderr));
    return 1;
  }
  auto renderer = render_gpu::Renderer::create(*device);
  if (!renderer) {
    return 1;
  }
  auto target = device->createRenderTarget(WIDTH, HEIGHT);
  if (!target) {
    return 1;
  }
  const auto list = sceneOf();
  for (auto warm = std::size_t{0}; !buildUploadOnly && warm < WARM_UP_FRAMES;
       ++warm) {
    if (!renderer->paint(list, *target)) {
      return 1;
    }
  }
  auto buffer = device->createBuffer(RECTS * sizeof(gpu::RectInstance));
  if (!buffer) {
    return 1;
  }
  const auto bytes = std::vector<std::byte>(RECTS * sizeof(gpu::RectInstance));
  auto buildMs = std::vector<double>{};
  auto uploadMs = std::vector<double>{};
  auto cpuMs = std::vector<double>{};
  buildMs.reserve(MEASURED_FRAMES);
  uploadMs.reserve(MEASURED_FRAMES);
  cpuMs.reserve(MEASURED_FRAMES);
  for (auto frame = std::size_t{0}; frame < MEASURED_FRAMES; ++frame) {
    const auto buildStart = std::chrono::steady_clock::now();
    if (!renderer->build(list)) {
      return 1;
    }
    const auto built = std::chrono::steady_clock::now() - buildStart;
    if (!device->beginFrame()) {
      return 1;
    }
    const auto uploadStart = std::chrono::steady_clock::now();
    if (!device->upload(*buffer, bytes)) {
      return 1;
    }
    const auto uploaded = std::chrono::steady_clock::now() - uploadStart;
    if (!device->endFrame()) {
      return 1;
    }
    const auto buildValue =
        std::chrono::duration<double, std::milli>(built).count();
    const auto uploadValue =
        std::chrono::duration<double, std::milli>(uploaded).count();
    buildMs.push_back(buildValue);
    uploadMs.push_back(uploadValue);
    cpuMs.push_back(buildValue + uploadValue);
  }
  auto metrics = std::vector<BenchMetric>{
      BenchMetric{.name = "render-gpu-10k-build-p95-ms",
                  .value = percentile(buildMs, P95),
                  .unit = "ms"},
      BenchMetric{.name = "render-gpu-10k-upload-p95-ms",
                  .value = percentile(uploadMs, P95),
                  .unit = "ms"},
      BenchMetric{.name = "render-gpu-10k-cpu-build-upload-p50-ms",
                  .value = percentile(cpuMs, P50),
                  .unit = "ms"},
      BenchMetric{.name = "render-gpu-10k-cpu-build-upload-p95-ms",
                  .value = percentile(cpuMs, P95),
                  .unit = "ms"},
  };
  if (!buildUploadOnly) {
    auto paintMs = std::vector<double>{};
    paintMs.reserve(MEASURED_FRAMES);
    for (auto frame = std::size_t{0}; frame < MEASURED_FRAMES; ++frame) {
      const auto start = std::chrono::steady_clock::now();
      if (!renderer->paint(list, *target)) {
        return 1;
      }
      const auto elapsed = std::chrono::steady_clock::now() - start;
      paintMs.push_back(
          std::chrono::duration<double, std::milli>(elapsed).count());
    }
    metrics.push_back(
        BenchMetric{.name = "render-gpu-10k-paint-wall-p95-ms-lavapipe",
                    .value = percentile(paintMs, P95),
                    .unit = "ms"});
  }
  if (const auto peak = peakResidentBytes(); peak > 0) {
    metrics.push_back(BenchMetric{.name = "peak-rss",
                                  .value = static_cast<double>(peak),
                                  .unit = "bytes"});
  }
  auto out = std::ostringstream{};
  for (const auto& metric : metrics) {
    out << metric.name << " " << metric.value << "\n";
  }
  static_cast<void>(std::fputs(out.str().c_str(), stdout));
  return writeBenchMetrics(metrics) ? 0 : 1;
}
