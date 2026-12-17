#include "frame-text-fixtures.hxx"
#include "frame-text-unit-fonts.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/text-store.hxx"
#include "scene/scene.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/style.hxx>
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
using nacar::test::GlyphBox;
using nacar::test::glyphBoxOf;
using nacar::test::makeTextTwin;
using nacar::test::primeTextTwin;
using nacar::test::setTextOf;
using nacar::test::syncTextTwin;
using nacar::test::TextTwin;

constexpr auto SANS_FILE = std::string_view{"nacar-test-sans.ttf"};
constexpr auto SIZE_DP = 16.0F;
constexpr auto RESOURCE = std::uint32_t{1};
constexpr auto BLOCK_BOX =
    nacar::Frame{.x = 4.0F, .y = 4.0F, .width = 80.0F, .height = 24.0F};
constexpr auto ROOT_FILL =
    Color{.red = 30, .green = 60, .blue = 200, .alpha = 255};
constexpr auto TEXT_FILL =
    Color{.red = 10, .green = 10, .blue = 10, .alpha = 255};

struct Twin : TextTwin
{
  NodeHandle text;
  NodeHandle block;
};

NodeHandle absoluteGroup(Scene& scene, nacar::Frame box)
{
  auto created = scene.createNode(NodeKind::group);
  REQUIRE(created.has_value());
  REQUIRE(scene.setStyle(*created, nacar::test::absoluteBox(box)).has_value());
  REQUIRE(scene.appendChild(scene.root(), *created).has_value());
  return *created;
}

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

struct FilledRect
{
  Scene& scene;
  nacar::Frame box;
  Color fill;
};

void addRectTo(const FilledRect& request)
{
  const auto& [scene, box, fill] = request;
  const auto rect = scene.createNode(NodeKind::rect);
  REQUIRE(rect.has_value());
  REQUIRE(scene.setStyle(*rect, nacar::test::absoluteBox(box)).has_value());
  REQUIRE(scene.setFill(*rect, fill).has_value());
  REQUIRE(scene.appendChild(scene.root(), *rect).has_value());
}

Twin makeTwin(std::string_view text)
{
  auto twin = Twin{makeTextTwin(frameTextFontBytes(SANS_FILE)), NodeHandle{},
                   NodeHandle{}};
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = text});
  setTextOf(*twin.referenceStore, nacar::frame::TextSpec{.resource = RESOURCE,
                                                         .font = 0U,
                                                         .sizeDp = SIZE_DP,
                                                         .text = text});
  for (auto* scene : {&twin.incremental, &twin.reference}) {
    auto& store =
        scene == &twin.incremental ? *twin.store : *twin.referenceStore;
    const auto block = absoluteGroup(*scene, BLOCK_BOX);
    const auto node = flowText(*scene, block);
    bindText(nacar::test::TextBinding{.tree = *scene,
                                      .node = node,
                                      .store = store,
                                      .resource = RESOURCE});
    REQUIRE(scene->setFill(node, TEXT_FILL).has_value());
    addRectTo(FilledRect{.scene = *scene,
                         .box = nacar::Frame{.x = 70.0F,
                                             .y = 4.0F,
                                             .width = 20.0F,
                                             .height = 10.0F},
                         .fill = ROOT_FILL});
    if (scene == &twin.incremental) {
      twin.block = block;
      twin.text = node;
    }
  }
  primeTextTwin(twin);
  return twin;
}

bool sameFrame(const nacar::Frame& first, const nacar::Frame& second)
{
  return first.x == second.x && first.y == second.y &&
         first.width == second.width && first.height == second.height;
}

nacar::Frame unionOf(const GlyphBox& first, const GlyphBox& second)
{
  const auto left = std::min(first.left, second.left);
  const auto top = std::min(first.top, second.top);
  const auto right = std::max(first.right, second.right);
  const auto bottom = std::max(first.bottom, second.bottom);
  return nacar::Frame{
      .x = static_cast<float>(left),
      .y = static_cast<float>(top),
      .width = static_cast<float>(right - left),
      .height = static_cast<float>(bottom - top),
  };
}

nacar::Frame boxFrame(const GlyphBox& box)
{
  return nacar::Frame{
      .x = static_cast<float>(box.left),
      .y = static_cast<float>(box.top),
      .width = static_cast<float>(box.right - box.left),
      .height = static_cast<float>(box.bottom - box.top),
  };
}

void setTextBoth(Twin& twin, std::string_view text)
{
  setTextOf(*twin.store, nacar::frame::TextSpec{.resource = RESOURCE,
                                                .font = 0U,
                                                .sizeDp = SIZE_DP,
                                                .text = text});
  setTextOf(*twin.referenceStore, nacar::frame::TextSpec{.resource = RESOURCE,
                                                         .font = 0U,
                                                         .sizeDp = SIZE_DP,
                                                         .text = text});
  REQUIRE(twin.incremental.setResource(twin.text, RESOURCE).has_value());
  REQUIRE(twin.reference.setResource(twin.text, RESOURCE).has_value());
}

}

TEST_CASE("changing the text of a text node damages exactly the union of its "
          "old and new glyph boxes, and paints the full repaint's pixels",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola");
  const auto oldBox = glyphBoxOf(twin.builder.list());
  REQUIRE(oldBox.glyphs > 0U);
  setTextBoth(twin, "Hola, mundo");
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  const auto newBox = glyphBoxOf(twin.builder.list());
  REQUIRE(newBox.glyphs > oldBox.glyphs);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), unionOf(oldBox, newBox)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("changing only the colour of a text node damages exactly its glyph "
          "box",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola, mundo");
  const auto before = glyphBoxOf(twin.builder.list());
  const auto recoloured =
      Color{.red = 200, .green = 20, .blue = 20, .alpha = 255};
  REQUIRE(twin.incremental.setFill(twin.text, recoloured).has_value());
  REQUIRE(twin.reference.setFill(twin.text, recoloured).has_value());
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  const auto after = glyphBoxOf(twin.builder.list());
  REQUIRE(after.glyphs == before.glyphs);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), boxFrame(before)));
  CHECK(sameFrame(result.damage.front(), boxFrame(after)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("moving a text node damages exactly the union of its old and new "
          "glyph boxes",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola, mundo");
  const auto before = glyphBoxOf(twin.builder.list());
  auto shifted = nacar::Style{};
  shifted.alignSelf = nacar::Align::flexStart;
  shifted.inset.left = nacar::test::pointsOf(3.0F);
  REQUIRE(twin.incremental.setStyle(twin.text, shifted).has_value());
  REQUIRE(twin.reference.setStyle(twin.text, shifted).has_value());
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  const auto after = glyphBoxOf(twin.builder.list());
  REQUIRE(after.glyphs == before.glyphs);
  REQUIRE(after.left == before.left + 3);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), unionOf(before, after)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("a same-length text change updates the glyphs in place and damages "
          "the union of the old and new glyph boxes",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola");
  const auto oldBox = glyphBoxOf(twin.builder.list());
  setTextBoth(twin, "Mola");
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  const auto newBox = glyphBoxOf(twin.builder.list());
  REQUIRE(newBox.glyphs == oldBox.glyphs);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), unionOf(oldBox, newBox)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("emptying a text node damages its old glyph box and leaves no "
          "glyphs behind",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola, mundo");
  const auto oldBox = glyphBoxOf(twin.builder.list());
  setTextBoth(twin, "");
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  REQUIRE(glyphBoxOf(twin.builder.list()).glyphs == 0U);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), boxFrame(oldBox)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("removing a text node damages its glyph box and its glyphs leave the "
          "display list",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola, mundo");
  const auto oldBox = glyphBoxOf(twin.builder.list());
  REQUIRE(twin.incremental.removeSubtree(twin.text).has_value());
  REQUIRE(twin.reference.removeSubtree(twin.text).has_value());
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  REQUIRE(glyphBoxOf(twin.builder.list()).glyphs == 0U);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), boxFrame(oldBox)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("a sibling added elsewhere keeps an unchanged text node's glyphs in "
          "the display list",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola, mundo");
  const auto before = glyphBoxOf(twin.builder.list());
  REQUIRE(before.glyphs > 0U);
  const auto sibling =
      nacar::Frame{.x = 40.0F, .y = 30.0F, .width = 20.0F, .height = 8.0F};
  addRectTo(
      FilledRect{.scene = twin.incremental, .box = sibling, .fill = ROOT_FILL});
  addRectTo(
      FilledRect{.scene = twin.reference, .box = sibling, .fill = ROOT_FILL});
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  const auto after = glyphBoxOf(twin.builder.list());
  REQUIRE(after.glyphs == before.glyphs);
  CHECK(sameFrame(boxFrame(after), boxFrame(before)));
  CHECK(result.mismatch.empty());
}

TEST_CASE("hiding a text node removes its glyphs and damages exactly its old "
          "glyph box",
          "[frame][text][incremental]")
{
  auto twin = makeTwin("Hola, mundo");
  const auto oldBox = glyphBoxOf(twin.builder.list());
  REQUIRE(twin.incremental.setVisible(twin.text, false).has_value());
  REQUIRE(twin.reference.setVisible(twin.text, false).has_value());
  const auto result = syncTextTwin(twin);
  INFO(result.mismatch);
  REQUIRE(glyphBoxOf(twin.builder.list()).glyphs == 0U);
  REQUIRE(result.damage.size() == 1U);
  CHECK(sameFrame(result.damage.front(), boxFrame(oldBox)));
  CHECK(result.mismatch.empty());
}
