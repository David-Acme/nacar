#include "frame-text-fixtures.hxx"
#include "frame-text-unit-fonts.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/text-store-errors.hxx"
#include "frame/text-store.hxx"
#include "render/atlas/atlas.hxx"
#include "scene/scene.hxx"
#include "text/font-face.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <nacar/layout/style.hxx>
#include <string_view>
#include <utility>

namespace
{
using nacar::frame::DisplayListBuilder;
using nacar::frame::TextSpec;
using nacar::scene::Color;
using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::test::addFont;
using nacar::test::bindText;
using nacar::test::frameTextFontBytes;
using nacar::test::makeStore;
using nacar::test::setTextOf;
using nacar::text::FontFace;
using nacar::text::ParagraphAlignment;
using nacar::text::ParagraphDirection;
using nacar::text::ParagraphLayout;
using nacar::text::ParagraphParams;

constexpr auto VIEWPORT = Viewport{.width = 240.0F, .height = 120.0F};
constexpr auto HOLA = std::string_view{"Hola, mundo"};
constexpr auto SIZE_DP = 16.0F;
constexpr auto RESOURCE = std::uint32_t{1};
constexpr auto SANS_FILE = std::string_view{"nacar-test-sans.ttf"};
constexpr auto UNBOUNDED_PX = nacar::text::MAX_LAYOUT_WIDTH_PX;

float pixelsOf(std::int32_t units)
{
  return std::ceil(static_cast<float>(units) /
                   static_cast<float>(nacar::text::POSITION_UNITS_PER_PIXEL));
}

FontFace sansFace()
{
  auto face = FontFace::load(frameTextFontBytes(SANS_FILE), 0U);
  REQUIRE(face.has_value());
  return std::move(face).value();
}

void layoutOf(FontFace& face, std::string_view text, double widthPx,
              ParagraphLayout& out)
{
  REQUIRE(nacar::text::layoutParagraph(
              ParagraphParams{.face = face,
                              .sizePx = static_cast<double>(SIZE_DP),
                              .text = text,
                              .widthPx = widthPx,
                              .direction = ParagraphDirection::automatic,
                              .alignment = ParagraphAlignment::start},
              out)
              .has_value());
}

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

NodeHandle addTextNode(Scene& scene, NodeHandle parent, nacar::Align alignSelf)
{
  auto created = scene.createNode(NodeKind::text);
  REQUIRE(created.has_value());
  auto style = nacar::Style{};
  style.alignSelf = alignSelf;
  REQUIRE(scene.setStyle(*created, style).has_value());
  REQUIRE(scene.appendChild(parent, *created).has_value());
  return *created;
}
}

TEST_CASE("a measured single-line text node takes the width and height its "
          "paragraph reports",
          "[frame][text][measure]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, RESOURCE, font, SIZE_DP, HOLA);
  auto scene = makeScene();
  const auto node = addTextNode(scene, scene.root(), nacar::Align::flexStart);
  bindText(scene, node, *store, RESOURCE);
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto face = sansFace();
  auto expected = ParagraphLayout{};
  layoutOf(face, HOLA, UNBOUNDED_PX, expected);
  const auto info = scene.info(node);
  REQUIRE(info.has_value());
  CHECK(info->frame.width == pixelsOf(expected.width()));
  CHECK(info->frame.height == pixelsOf(expected.height()));
  CHECK(info->frame.width > 0.0F);
  CHECK(info->frame.height > 0.0F);
}

TEST_CASE("the measure callback wraps text to the width the constraint offers, "
          "and matches the paragraph layout at that width",
          "[frame][text][measure]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, RESOURCE, font, SIZE_DP, HOLA);
  const auto measure = store->measureOf(RESOURCE);
  auto face = sansFace();

  auto single = ParagraphLayout{};
  layoutOf(face, HOLA, UNBOUNDED_PX, single);
  const auto unbounded =
      measure.callback(measure.context,
                       nacar::MeasureRequest{.width = nacar::Constraint{},
                                             .height = {}});
  CHECK(unbounded.width == pixelsOf(single.width()));
  CHECK(unbounded.height == pixelsOf(single.height()));

  const auto offered = pixelsOf(single.width()) / 2.0F;
  auto wrapped = ParagraphLayout{};
  layoutOf(face, HOLA, static_cast<double>(offered), wrapped);
  REQUIRE(wrapped.lines().size() >= 2U);
  const auto atMost =
      measure.callback(measure.context,
                       nacar::MeasureRequest{
                           .width =
                               nacar::Constraint{.mode =
                                                     nacar::MeasureMode::atMost,
                                                 .points = offered},
                           .height = {}});
  CHECK(atMost.width == pixelsOf(wrapped.width()));
  CHECK(atMost.height == pixelsOf(wrapped.height()));
  CHECK(atMost.width <= offered);
  CHECK(atMost.height > unbounded.height);

  const auto exactly = measure.callback(
      measure.context,
      nacar::MeasureRequest{
          .width = nacar::Constraint{.mode = nacar::MeasureMode::exactly,
                                     .points = offered},
          .height = {}});
  CHECK(exactly.width == pixelsOf(wrapped.width()));
  CHECK(exactly.height == pixelsOf(wrapped.height()));
}

TEST_CASE("a text node in a row takes its measured width and the flex-grow "
          "sibling takes the rest",
          "[frame][text][layout]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, RESOURCE, font, SIZE_DP, HOLA);
  auto scene = makeScene();
  auto row = nacar::Style{};
  row.positionType = nacar::PositionType::absolute;
  row.flexDirection = nacar::FlexDirection::row;
  row.alignItems = nacar::Align::flexStart;
  row.inset.left = nacar::test::pointsOf(0.0F);
  row.inset.top = nacar::test::pointsOf(0.0F);
  row.width = nacar::test::pointsOf(200.0F);
  row.height = nacar::test::pointsOf(40.0F);
  auto container = scene.createNode(NodeKind::group);
  REQUIRE(container.has_value());
  REQUIRE(scene.setStyle(*container, row).has_value());
  REQUIRE(scene.appendChild(scene.root(), *container).has_value());
  const auto text = addTextNode(scene, *container, nacar::Align::flexStart);
  bindText(scene, text, *store, RESOURCE);
  auto grow = nacar::Style{};
  grow.flexGrow = 1.0F;
  grow.height = nacar::test::pointsOf(10.0F);
  const auto sibling = scene.createNode(NodeKind::rect);
  REQUIRE(sibling.has_value());
  REQUIRE(scene.setStyle(*sibling, grow).has_value());
  REQUIRE(scene.appendChild(*container, *sibling).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto textInfo = scene.info(text);
  const auto siblingInfo = scene.info(*sibling);
  REQUIRE(textInfo.has_value());
  REQUIRE(siblingInfo.has_value());
  CHECK(textInfo->frame.x == 0.0F);
  CHECK(textInfo->frame.width > 0.0F);
  CHECK(textInfo->frame.width < 200.0F);
  CHECK(siblingInfo->frame.x == textInfo->frame.width);
  CHECK(siblingInfo->frame.width == 200.0F - textInfo->frame.width);
}

TEST_CASE("setText rejects an unknown font and a size out of range, and keeps "
          "the text it had",
          "[frame][text]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, RESOURCE, font, SIZE_DP, HOLA);
  const auto measure = store->measureOf(RESOURCE);
  const auto before =
      measure.callback(measure.context,
                       nacar::MeasureRequest{.width = nacar::Constraint{},
                                             .height = {}});

  const auto unknown = store->setText(TextSpec{.resource = RESOURCE,
                                               .font = font + 7U,
                                               .sizeDp = SIZE_DP,
                                               .text = "x"});
  REQUIRE(!unknown.has_value());
  CHECK(nacar::is(unknown.error(), nacar::frame_errors::UNKNOWN_FONT));

  const auto tooSmall = store->setText(TextSpec{.resource = RESOURCE,
                                                .font = font,
                                                .sizeDp = 0.5F,
                                                .text = "x"});
  REQUIRE(!tooSmall.has_value());
  CHECK(nacar::is(tooSmall.error(), nacar::frame_errors::INVALID_TEXT_SIZE));

  const auto notANumber =
      store->setText(TextSpec{.resource = RESOURCE,
                              .font = font,
                              .sizeDp = std::numeric_limits<float>::quiet_NaN(),
                              .text = "x"});
  REQUIRE(!notANumber.has_value());
  CHECK(nacar::is(notANumber.error(), nacar::frame_errors::INVALID_TEXT_SIZE));

  const auto after =
      measure.callback(measure.context,
                       nacar::MeasureRequest{.width = nacar::Constraint{},
                                             .height = {}});
  CHECK(after.width == before.width);
  CHECK(after.height == before.height);
}

TEST_CASE("a builder without a text store counts a text node as skipped and "
          "emits no glyphs",
          "[frame][text]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, RESOURCE, font, SIZE_DP, HOLA);
  auto scene = makeScene();
  const auto node = addTextNode(scene, scene.root(), nacar::Align::flexStart);
  bindText(scene, node, *store, RESOURCE);
  REQUIRE(
      scene.setFill(node, Color{.red = 0, .green = 0, .blue = 0, .alpha = 255})
          .has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  auto builder = DisplayListBuilder{};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  CHECK(builder.counters().textSkipped == 1U);
  CHECK(builder.counters().text == 0U);
  CHECK(builder.list().masks.empty());
}

TEST_CASE("each glyph of a text node is one mask in the node's fill colour "
          "scaled by its opacity",
          "[frame][text]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, RESOURCE, font, SIZE_DP, HOLA);
  auto scene = makeScene();
  const auto node = addTextNode(scene, scene.root(), nacar::Align::flexStart);
  bindText(scene, node, *store, RESOURCE);
  REQUIRE(scene
              .setFill(node,
                       Color{.red = 200, .green = 10, .blue = 20, .alpha = 255})
              .has_value());
  REQUIRE(scene.setOpacity(node, 0.5F).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  auto builder = DisplayListBuilder{&*store};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());

  const auto& list = builder.list();
  CHECK(builder.counters().text == 1U);
  CHECK(builder.counters().textSkipped == 0U);
  CHECK(list.masks.size() >= 9U);
  CHECK(list.masks.size() <= 10U);
  CHECK(list.order.size() == list.masks.size());
  for (const auto& mask : list.masks) {
    CHECK(mask.color.red == 200);
    CHECK(mask.color.green == 10);
    CHECK(mask.color.blue == 20);
    CHECK(mask.color.alpha == 128);
    CHECK(mask.stride == nacar::render::DESKTOP_ATLAS_CONFIG.plotSize);
    CHECK(mask.alpha.size() >= static_cast<std::size_t>(mask.width));
  }
}

TEST_CASE("removing text nodes releases their bindings, and a thousand "
          "create-and-remove cycles leave none behind",
          "[frame][text]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  auto scene = makeScene();
  scene.setResourceRelease(store->releaseOf());
  const auto baseline = store->bindingCount();
  for (auto cycle = std::uint32_t{0}; cycle < std::uint32_t{1000}; ++cycle) {
    const auto resource = cycle + 1U;
    auto created = scene.createNode(NodeKind::text);
    REQUIRE(created.has_value());
    REQUIRE(scene.appendChild(scene.root(), *created).has_value());
    setTextOf(*store, resource, font, 14.0F, "hola");
    bindText(scene, *created, *store, resource);
    REQUIRE(store->bindingCount() == baseline + 1U);
    REQUIRE(scene.removeSubtree(*created).has_value());
    REQUIRE(store->bindingCount() == baseline);
  }
  CHECK(store->bindingCount() == baseline);
}

TEST_CASE("a binding lives while any node uses its resource, and is released "
          "when its last user removes it or moves to another resource",
          "[frame][text]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  auto scene = makeScene();
  scene.setResourceRelease(store->releaseOf());
  const auto baseline = store->bindingCount();
  const auto addText = [&] {
    auto created = scene.createNode(NodeKind::text);
    REQUIRE(created.has_value());
    REQUIRE(scene.appendChild(scene.root(), *created).has_value());
    return *created;
  };

  setTextOf(*store, 1U, font, 14.0F, "hola");
  const auto first = addText();
  bindText(scene, first, *store, 1U);
  const auto second = addText();
  bindText(scene, second, *store, 1U);
  CHECK(store->bindingCount() == baseline + 1U);

  REQUIRE(scene.removeSubtree(first).has_value());
  CHECK(store->bindingCount() == baseline + 1U);

  setTextOf(*store, 2U, font, 14.0F, "adios");
  bindText(scene, second, *store, 2U);
  CHECK(store->bindingCount() == baseline + 1U);

  REQUIRE(scene.removeSubtree(second).has_value());
  CHECK(store->bindingCount() == baseline);
}
