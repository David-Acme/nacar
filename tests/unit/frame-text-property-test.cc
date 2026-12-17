#include "frame-text-fixtures.hxx"
#include "frame-text-unit-fonts.hxx"
#include "frame/text-store.hxx"
#include "property.hxx"
#include "scene/scene.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::test::bindText;
using nacar::test::frameTextFontBytes;
using nacar::test::makeTextTwin;
using nacar::test::primeTextTwin;
using nacar::test::setTextOf;
using nacar::test::syncTextTwin;
using nacar::test::TextTwin;
using Random = nacar::test::SeededRandom;

constexpr auto PROPERTY_SEED = std::uint64_t{20261216};
constexpr auto SANS_FILE = std::string_view{"nacar-test-sans.ttf"};
constexpr auto STEPS_PER_CASE = std::size_t{12};
constexpr auto MAX_BATCH = std::size_t{4};
constexpr auto INITIAL_NODES = std::size_t{4};
constexpr auto RESOURCE_COUNT = std::uint32_t{3};
constexpr auto SIZE_CHOICES = std::array<float, 4>{12.0F, 16.0F, 20.0F, 24.0F};
constexpr auto WORDS = std::array<std::string_view, 7>{
    "", "Hola", "Hola, mundo", "mundo", "a b c", "WWW", "xy",
};
constexpr auto OPACITIES = std::array<float, 5>{0.0F, 0.25F, 0.5F, 0.75F, 1.0F};

struct Entry
{
  NodeHandle incremental{};
  NodeHandle reference{};
  NodeKind kind = NodeKind::group;
  std::uint32_t resource = 0;
};

struct Model
{
  TextTwin twin;
  std::vector<Entry> entries;
};

nacar::Frame randomBox(Random& random)
{
  const auto half = [&random](std::int64_t low, std::int64_t high) {
    return static_cast<float>(random.between(low, high)) * 0.5F;
  };
  return nacar::Frame{
      .x = half(-16, 150),
      .y = half(-8, 70),
      .width = half(0, 120),
      .height = half(0, 60),
  };
}

Color randomColour(Random& random)
{
  return Color{
      .red = static_cast<std::uint8_t>(random.below(256)),
      .green = static_cast<std::uint8_t>(random.below(256)),
      .blue = static_cast<std::uint8_t>(random.below(256)),
      .alpha = static_cast<std::uint8_t>(random.below(256)),
  };
}

bool live(const Model& model, std::size_t index)
{
  return index < model.entries.size() &&
         model.twin.incremental.hasNode(model.entries[index].incremental) &&
         model.twin.reference.hasNode(model.entries[index].reference);
}

std::optional<std::size_t> pickLive(Random& random, const Model& model)
{
  auto candidates = std::vector<std::size_t>{};
  for (auto index = std::size_t{0}; index < model.entries.size(); ++index) {
    if (live(model, index)) {
      candidates.push_back(index);
    }
  }
  if (candidates.empty()) {
    return std::nullopt;
  }
  return candidates[random.below(candidates.size())];
}

struct ParentLookup
{
  Scene& scene;
  const Model& model;
  std::optional<std::size_t> index;
  bool incremental{};
};

NodeHandle parentIn(const ParentLookup& request)
{
  const auto& [scene, model, index, incremental] = request;
  if (!index.has_value()) {
    return scene.root();
  }
  const auto& entry = model.entries[*index];
  return incremental ? entry.incremental : entry.reference;
}

struct NodeDraw
{
  Model& model;
  Random& random;
  NodeKind kind{};
};

void addNode(const NodeDraw& request)
{
  const auto& [model, random, kind] = request;
  auto parent = pickLive(random, model);
  if (parent.has_value() && model.entries[*parent].kind == NodeKind::text) {
    parent = std::nullopt;
  }
  const auto box = randomBox(random);
  const auto resource =
      1U + static_cast<std::uint32_t>(random.below(RESOURCE_COUNT));
  const auto colour = randomColour(random);
  auto entry = Entry{.incremental = NodeHandle{},
                     .reference = NodeHandle{},
                     .kind = kind,
                     .resource = resource};
  for (const auto incremental : {true, false}) {
    auto& scene = incremental ? model.twin.incremental : model.twin.reference;
    auto& store = incremental ? *model.twin.store : *model.twin.referenceStore;
    const auto created = scene.createNode(kind);
    if (!created.has_value()) {
      return;
    }
    auto style = nacar::Style{};
    if (kind == NodeKind::text) {
      style.alignSelf = nacar::Align::flexStart;
    }
    else {
      style = nacar::test::absoluteBox(box);
    }
    static_cast<void>(scene.setStyle(*created, style));
    static_cast<void>(
        scene.appendChild(parentIn(ParentLookup{.scene = scene,
                                                .model = model,
                                                .index = parent,
                                                .incremental = incremental}),
                          *created));
    static_cast<void>(scene.setFill(*created, colour));
    if (kind == NodeKind::text) {
      bindText(nacar::test::TextBinding{.tree = scene,
                                        .node = *created,
                                        .store = store,
                                        .resource = resource});
    }
    if (incremental) {
      entry.incremental = *created;
    }
    else {
      entry.reference = *created;
    }
  }
  model.entries.push_back(entry);
}

struct SideView
{
  Scene& scene;
  bool incremental{};
};

void forEachSide(Model& model, auto apply)
{
  apply(SideView{.scene = model.twin.incremental, .incremental = true});
  apply(SideView{.scene = model.twin.reference, .incremental = false});
}

void setTextOfResource(Model& model, Random& random)
{
  const auto resource =
      1U + static_cast<std::uint32_t>(random.below(RESOURCE_COUNT));
  const auto word = WORDS.at(random.below(WORDS.size()));
  const auto size = SIZE_CHOICES.at(random.below(SIZE_CHOICES.size()));
  setTextOf(*model.twin.store, nacar::frame::TextSpec{.resource = resource,
                                                      .font = 0U,
                                                      .sizeDp = size,
                                                      .text = word});
  setTextOf(*model.twin.referenceStore,
            nacar::frame::TextSpec{.resource = resource,
                                   .font = 0U,
                                   .sizeDp = size,
                                   .text = word});
  for (auto index = std::size_t{0}; index < model.entries.size(); ++index) {
    const auto& entry = model.entries[index];
    if (entry.kind != NodeKind::text || entry.resource != resource ||
        !live(model, index)) {
      continue;
    }
    static_cast<void>(
        model.twin.incremental.setResource(entry.incremental, resource));
    static_cast<void>(
        model.twin.reference.setResource(entry.reference, resource));
  }
}

void applyOperation(Model& model, Random& random)
{
  const auto operation = random.below(12);
  if (operation <= 2) {
    addNode(NodeDraw{.model = model, .random = random, .kind = NodeKind::text});
    return;
  }
  if (operation == 3) {
    addNode(
        NodeDraw{.model = model, .random = random, .kind = NodeKind::group});
    return;
  }
  if (operation == 4) {
    addNode(NodeDraw{.model = model, .random = random, .kind = NodeKind::rect});
    return;
  }
  if (operation == 5) {
    setTextOfResource(model, random);
    return;
  }
  const auto target = pickLive(random, model);
  if (!target.has_value()) {
    return;
  }
  const auto entry = model.entries[*target];
  const auto colour = randomColour(random);
  const auto opacity = OPACITIES.at(random.below(OPACITIES.size()));
  switch (operation) {
    case 6:
      forEachSide(model, [&](const SideView& side) {
        const auto& [scene, incremental] = side;
        static_cast<void>(
            scene.setFill(incremental ? entry.incremental : entry.reference,
                          colour));
      });
      break;
    case 7:
      forEachSide(model, [&](const SideView& side) {
        const auto& [scene, incremental] = side;
        static_cast<void>(
            scene.setOpacity(incremental ? entry.incremental : entry.reference,
                             opacity));
      });
      break;
    case 8: {
      const auto box = randomBox(random);
      forEachSide(model, [&](const SideView& side) {
        const auto& [scene, incremental] = side;
        auto style = nacar::Style{};
        if (entry.kind == NodeKind::text) {
          style.alignSelf = nacar::Align::flexStart;
          style.inset.left = nacar::test::pointsOf(box.x / 4.0F);
        }
        else {
          style = nacar::test::absoluteBox(box);
        }
        static_cast<void>(
            scene.setStyle(incremental ? entry.incremental : entry.reference,
                           style));
      });
      break;
    }
    case 9: {
      const auto clips = random.below(2) == 0U;
      forEachSide(model, [&](const SideView& side) {
        const auto& [scene, incremental] = side;
        static_cast<void>(scene.setClipsChildren(incremental ? entry.incremental
                                                             : entry.reference,
                                                 clips));
      });
      break;
    }
    case 10:
      forEachSide(model, [&](const SideView& side) {
        const auto& [scene, incremental] = side;
        static_cast<void>(scene.removeSubtree(incremental ? entry.incremental
                                                          : entry.reference));
      });
      break;
    default:
      break;
  }
}

std::optional<std::string> runCase(std::uint64_t caseSeed, std::size_t maxBatch)
{
  auto model =
      Model{.twin = makeTextTwin(frameTextFontBytes(SANS_FILE)), .entries = {}};
  primeTextTwin(model.twin);
  auto random = Random{caseSeed};
  for (auto index = std::size_t{0}; index < INITIAL_NODES; ++index) {
    applyOperation(model, random);
  }
  for (auto step = std::size_t{0}; step < STEPS_PER_CASE; ++step) {
    const auto batch = 1U + random.below(maxBatch);
    for (auto count = std::size_t{0}; count < batch; ++count) {
      applyOperation(model, random);
    }
    const auto result = syncTextTwin(model.twin);
    if (!result.mismatch.empty()) {
      return "step " + std::to_string(step) + ": " + result.mismatch;
    }
  }
  return std::nullopt;
}
}

TEST_CASE("random text nodes and random mutations: after every mutation the "
          "incremental display list and paint equal a full rebuild",
          "[frame][text][property]")
{
  nacar::test_support::checkProperty(nacar::test_support::PropertySpec{
      .name = "frame text incremental build after every mutation",
      .seed = PROPERTY_SEED,
      .generate = [](Random& random) { return random.next(); },
      .check =
          [](std::uint64_t caseSeed) {
            auto failure = runCase(caseSeed, 1);
            if (failure.has_value()) {
              *failure += " (case seed " + std::to_string(caseSeed) + ")";
            }
            return failure;
          }});
}

TEST_CASE("random text nodes and random batches of mutations: the incremental "
          "display list and paint equal a full rebuild after each batch",
          "[frame][text][property]")
{
  nacar::test_support::checkProperty(nacar::test_support::PropertySpec{
      .name = "frame text incremental build after each batch",
      .seed = PROPERTY_SEED + 1U,
      .generate = [](Random& random) { return random.next(); },
      .check =
          [](std::uint64_t caseSeed) {
            auto failure = runCase(caseSeed, MAX_BATCH);
            if (failure.has_value()) {
              *failure += " (case seed " + std::to_string(caseSeed) + ")";
            }
            return failure;
          }});
}
