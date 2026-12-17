#include "frame-text-fixtures.hxx"
#include "frame-text-unit-fonts.hxx"
#include "frame/text-store.hxx"
#include "render/atlas/atlas.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/layout/style.hxx>
#include <string_view>
#include <vector>

namespace
{
using nacar::render::AtlasConfig;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::test::bindText;
using nacar::test::frameTextFontBytes;
using nacar::test::makeTextTwin;
using nacar::test::primeTextTwin;
using nacar::test::setTextOf;
using nacar::test::syncTextTwin;

constexpr auto SANS_FILE = std::string_view{"nacar-test-sans.ttf"};
constexpr auto HOLA = std::string_view{"Hola, mundo"};
constexpr auto FOUR_PLOTS = AtlasConfig{
    .pageSize = 256,
    .maxPages = 1,
    .padding = 1,
    .plotSize = 128,
};
constexpr auto FIRST_SIZE_DP = 14.0F;
constexpr auto STEPS = std::size_t{40};
constexpr auto NODE_COUNT = std::uint32_t{2};

NodeHandle flowText(Scene& scene, NodeHandle parent)
{
  auto created = scene.createNode(NodeKind::text);
  REQUIRE(created.has_value());
  auto style = nacar::Style{};
  style.alignSelf = nacar::Align::flexStart;
  REQUIRE(scene.setStyle(*created, style).has_value());
  REQUIRE(scene.appendChild(parent, *created).has_value());
  return *created;
}
}

TEST_CASE("glyphs that evict a plot between frames force a rebuild, and the "
          "display list still equals a full rebuild",
          "[frame][text][incremental][atlas]")
{
  auto twin = makeTextTwin(frameTextFontBytes(SANS_FILE), FOUR_PLOTS);
  auto incremental = std::vector<NodeHandle>{};
  auto reference = std::vector<NodeHandle>{};
  for (auto resource = std::uint32_t{1}; resource <= NODE_COUNT; ++resource) {
    setTextOf(*twin.store, nacar::frame::TextSpec{.resource = resource,
                                                  .font = 0U,
                                                  .sizeDp = FIRST_SIZE_DP,
                                                  .text = HOLA});
    setTextOf(*twin.referenceStore,
              nacar::frame::TextSpec{.resource = resource,
                                     .font = 0U,
                                     .sizeDp = FIRST_SIZE_DP,
                                     .text = HOLA});
    incremental.push_back(flowText(twin.incremental, twin.incremental.root()));
    reference.push_back(flowText(twin.reference, twin.reference.root()));
    bindText(nacar::test::TextBinding{.tree = twin.incremental,
                                      .node = incremental.back(),
                                      .store = *twin.store,
                                      .resource = resource});
    bindText(nacar::test::TextBinding{.tree = twin.reference,
                                      .node = reference.back(),
                                      .store = *twin.referenceStore,
                                      .resource = resource});
    REQUIRE(twin.incremental
                .setFill(incremental.back(), nacar::scene::Color{.red = 10,
                                                                 .green = 10,
                                                                 .blue = 10,
                                                                 .alpha = 255})
                .has_value());
    REQUIRE(twin.reference
                .setFill(reference.back(), nacar::scene::Color{.red = 10,
                                                               .green = 10,
                                                               .blue = 10,
                                                               .alpha = 255})
                .has_value());
  }
  primeTextTwin(twin);

  for (auto step = std::size_t{1}; step <= STEPS; ++step) {
    const auto size = FIRST_SIZE_DP + static_cast<float>(step);
    for (auto resource = std::uint32_t{1}; resource <= NODE_COUNT; ++resource) {
      setTextOf(*twin.store, nacar::frame::TextSpec{.resource = resource,
                                                    .font = 0U,
                                                    .sizeDp = size,
                                                    .text = HOLA});
      setTextOf(*twin.referenceStore,
                nacar::frame::TextSpec{.resource = resource,
                                       .font = 0U,
                                       .sizeDp = size,
                                       .text = HOLA});
      REQUIRE(twin.incremental.setResource(incremental[resource - 1U], resource)
                  .has_value());
      REQUIRE(twin.reference.setResource(reference[resource - 1U], resource)
                  .has_value());
    }
    const auto result = syncTextTwin(twin);
    INFO("step " << step << ": " << result.mismatch);
    CHECK(result.mismatch.empty());
  }
  CHECK(twin.store->atlas().activePlotCount() == 4U);
  CHECK(twin.store->plotEvictions() > 0U);
}
