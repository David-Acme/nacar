#include "frame-text-fixtures.hxx"
#include "frame-text-unit-fonts.hxx"
#include "frame/display-list-builder.hxx"
#include "frame/text-store-errors.hxx"
#include "frame/text-store.hxx"
#include "render/atlas/atlas.hxx"
#include "scene/scene.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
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
  auto face = FontFace::load(frameTextFontBytes(SANS_FILE),
                             nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  return std::move(face).value();
}

struct LayoutRequest
{
  FontFace& face;
  std::string_view text;
  double widthPx;
  ParagraphLayout& out;
};

void layoutOf(const LayoutRequest& request)
{
  const auto& [face, text, widthPx, out] = request;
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

nacar::Size measuredBy(const nacar::MeasureFunction& measure,
                       nacar::MeasureRequest request)
{
  request.key = measure.key;
  return measure.callback(measure.context, request);
}

Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

struct TextNodeSpec
{
  Scene& tree;
  NodeHandle parent;
  nacar::Align alignSelf{};
};

NodeHandle addTextNode(const TextNodeSpec& spec)
{
  const auto& [tree, parent, alignSelf] = spec;
  auto created = tree.createNode(NodeKind::text);
  REQUIRE(created.has_value());
  auto style = nacar::Style{};
  style.alignSelf = alignSelf;
  REQUIRE(tree.setStyle(*created, style).has_value());
  REQUIRE(tree.appendChild(parent, *created).has_value());
  return *created;
}
}

TEST_CASE("a measured single-line text node takes the width and height its "
          "paragraph reports",
          "[frame][text][measure]")
{
  const auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  auto scene = makeScene();
  const auto node =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = scene.root(),
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = node,
                                    .store = *store,
                                    .resource = RESOURCE});
  REQUIRE(scene.update(VIEWPORT).has_value());

  auto face = sansFace();
  auto expected = ParagraphLayout{};
  layoutOf(LayoutRequest{.face = face,
                         .text = HOLA,
                         .widthPx = UNBOUNDED_PX,
                         .out = expected});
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
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  const auto measure = store->measureOf(RESOURCE);
  auto face = sansFace();

  auto single = ParagraphLayout{};
  layoutOf(LayoutRequest{.face = face,
                         .text = HOLA,
                         .widthPx = UNBOUNDED_PX,
                         .out = single});
  const auto unbounded =
      measuredBy(measure, nacar::MeasureRequest{.width = nacar::Constraint{},
                                                .height = {}});
  CHECK(unbounded.width == pixelsOf(single.width()));
  CHECK(unbounded.height == pixelsOf(single.height()));

  const auto offered = pixelsOf(single.width()) / 2.0F;
  auto wrapped = ParagraphLayout{};
  layoutOf(LayoutRequest{.face = face,
                         .text = HOLA,
                         .widthPx = static_cast<double>(offered),
                         .out = wrapped});
  REQUIRE(wrapped.lines().size() >= 2U);
  const auto atMost =
      measuredBy(measure,
                 nacar::MeasureRequest{
                     .width =
                         nacar::Constraint{.mode = nacar::MeasureMode::atMost,
                                           .points = offered},
                     .height = {}});
  CHECK(atMost.width == pixelsOf(wrapped.width()));
  CHECK(atMost.height == pixelsOf(wrapped.height()));
  CHECK(atMost.width <= offered);
  CHECK(atMost.height > unbounded.height);

  const auto exactly =
      measuredBy(measure,
                 nacar::MeasureRequest{
                     .width =
                         nacar::Constraint{.mode = nacar::MeasureMode::exactly,
                                           .points = offered},
                     .height = {}});
  CHECK(exactly.width == pixelsOf(wrapped.width()));
  CHECK(exactly.height == pixelsOf(wrapped.height()));
}

TEST_CASE("a text node in a row takes its measured width and the flex-grow "
          "sibling takes the rest",
          "[frame][text][layout]")
{
  const auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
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
  const auto text =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = *container,
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = text,
                                    .store = *store,
                                    .resource = RESOURCE});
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
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  const auto measure = store->measureOf(RESOURCE);
  const auto before =
      measuredBy(measure, nacar::MeasureRequest{.width = nacar::Constraint{},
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
      measuredBy(measure, nacar::MeasureRequest{.width = nacar::Constraint{},
                                                .height = {}});
  CHECK(after.width == before.width);
  CHECK(after.height == before.height);
}

TEST_CASE("a builder without a text store counts a text node as skipped and "
          "emits no glyphs",
          "[frame][text]")
{
  const auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  auto scene = makeScene();
  const auto node =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = scene.root(),
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = node,
                                    .store = *store,
                                    .resource = RESOURCE});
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
  const auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  auto scene = makeScene();
  const auto node =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = scene.root(),
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = node,
                                    .store = *store,
                                    .resource = RESOURCE});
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
    CHECK(mask.alpha.size() ==
          static_cast<std::size_t>(mask.height - 1U) * mask.stride +
              mask.width);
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
    setTextOf(*store, nacar::frame::TextSpec{.resource = resource,
                                             .font = font,
                                             .sizeDp = 14.0F,
                                             .text = "hola"});
    bindText(nacar::test::TextBinding{.tree = scene,
                                      .node = *created,
                                      .store = *store,
                                      .resource = resource});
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

  setTextOf(*store, nacar::frame::TextSpec{.resource = 1U,
                                           .font = font,
                                           .sizeDp = 14.0F,
                                           .text = "hola"});
  const auto first = addText();
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = first,
                                    .store = *store,
                                    .resource = 1U});
  const auto second = addText();
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = second,
                                    .store = *store,
                                    .resource = 1U});
  CHECK(store->bindingCount() == baseline + 1U);

  REQUIRE(scene.removeSubtree(first).has_value());
  CHECK(store->bindingCount() == baseline + 1U);

  setTextOf(*store, nacar::frame::TextSpec{.resource = 2U,
                                           .font = font,
                                           .sizeDp = 14.0F,
                                           .text = "adios"});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = second,
                                    .store = *store,
                                    .resource = 2U});
  CHECK(store->bindingCount() == baseline + 1U);

  REQUIRE(scene.removeSubtree(second).has_value());
  CHECK(store->bindingCount() == baseline);
}

TEST_CASE("a node that still holds the measure of a released resource gets "
          "no text, never another resource's text",
          "[frame][text][measure]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE + 1U,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = "adios, mundo largo"});
  auto scene = makeScene();
  scene.setResourceRelease(store->releaseOf());
  const auto node =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = scene.root(),
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = node,
                                    .store = *store,
                                    .resource = RESOURCE});
  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(scene.info(node)->frame.width > 0.0F);

  REQUIRE(scene.setResource(node, RESOURCE + 1U).has_value());
  CHECK(store->bindingCount() == 1U);
  REQUIRE(scene.update(VIEWPORT).has_value());
  CHECK(scene.info(node)->frame.width == 0.0F);
  CHECK(scene.info(node)->frame.height == 0.0F);
}

TEST_CASE("one setText and one frame of a single-line text node lay out once "
          "and rasterize each glyph once",
          "[frame][text][cache]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = "ALA"});
  auto scene = makeScene();
  const auto node =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = scene.root(),
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = node,
                                    .store = *store,
                                    .resource = RESOURCE});
  REQUIRE(
      scene.setFill(node, Color{.red = 0, .green = 0, .blue = 0, .alpha = 255})
          .has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  auto builder = DisplayListBuilder{&*store};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  CHECK(builder.counters().text == 1U);
  CHECK(store->layouts() == 1U);
  CHECK(store->rasterizations() == 2U);
  CHECK(store->glyphLookups() == 6U);
}

TEST_CASE("an unchanged frame lays out no text and rasterizes no glyph",
          "[frame][text][cache]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = "ALA"});
  auto scene = makeScene();
  const auto node =
      addTextNode(TextNodeSpec{.tree = scene,
                               .parent = scene.root(),
                               .alignSelf = nacar::Align::flexStart});
  bindText(nacar::test::TextBinding{.tree = scene,
                                    .node = node,
                                    .store = *store,
                                    .resource = RESOURCE});
  REQUIRE(
      scene.setFill(node, Color{.red = 0, .green = 0, .blue = 0, .alpha = 255})
          .has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  auto builder = DisplayListBuilder{&*store};
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  const auto layouts = store->layouts();
  const auto rasterizations = store->rasterizations();
  const auto lookups = store->glyphLookups();
  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  CHECK(store->layouts() == layouts);
  CHECK(store->rasterizations() == rasterizations);
  CHECK(store->glyphLookups() == lookups);
  REQUIRE(
      scene
          .setFill(node, Color{.red = 255, .green = 0, .blue = 0, .alpha = 255})
          .has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  REQUIRE(builder.build(scene, VIEWPORT).has_value());
  CHECK(store->layouts() == layouts);
  CHECK(store->rasterizations() == rasterizations);
  CHECK(store->glyphLookups() - lookups == 3U);
}

TEST_CASE("measuring unchanged wrapped text at one width lays it out once",
          "[frame][text][cache]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  const auto measure = store->measureOf(RESOURCE);
  const auto request = nacar::MeasureRequest{
      .width = nacar::Constraint{.mode = nacar::MeasureMode::exactly,
                                 .points = 20.0F}};
  const auto before = store->layouts();
  const auto first = measuredBy(measure, request);
  CHECK(store->layouts() == before + 1U);
  const auto second = measuredBy(measure, request);
  CHECK(store->layouts() == before + 1U);
  CHECK(second.width == first.width);
  CHECK(second.height == first.height);
  CHECK(first.height > 0.0F);
}

TEST_CASE("a single left-to-right line lays out the same at the width that "
          "holds it as at the widest width",
          "[frame][text][cache]")
{
  auto face = sansFace();
  for (const auto text :
       {std::string_view{"ALA"}, HOLA, std::string_view{"Hola mundo, hola"}}) {
    auto widest = ParagraphLayout{};
    layoutOf(LayoutRequest{.face = face,
                           .text = text,
                           .widthPx = UNBOUNDED_PX,
                           .out = widest});
    REQUIRE(widest.lines().size() == 1U);
    REQUIRE(!widest.rightToLeft());
    const auto tight =
        static_cast<double>(widest.width()) /
        static_cast<double>(nacar::text::POSITION_UNITS_PER_PIXEL);
    auto fitted = ParagraphLayout{};
    layoutOf(LayoutRequest{.face = face,
                           .text = text,
                           .widthPx = tight,
                           .out = fitted});
    REQUIRE(fitted.glyphs().size() == widest.glyphs().size());
    CHECK(fitted.width() == widest.width());
    CHECK(fitted.height() == widest.height());
    for (auto index = std::size_t{0}; index < widest.glyphs().size(); ++index) {
      const auto& expected = widest.glyphs()[index];
      const auto& actual = fitted.glyphs()[index];
      CHECK(actual.glyphId == expected.glyphId);
      CHECK(actual.x == expected.x);
      CHECK(actual.y == expected.y);
      CHECK(actual.advance == expected.advance);
    }
  }
}

TEST_CASE("a measured width that the paint also uses lays out once",
          "[frame][text][cache]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  const auto measure = store->measureOf(RESOURCE);
  const auto extent = store->extentOf(RESOURCE);
  const auto before = store->layouts();
  static_cast<void>(
      measuredBy(measure,
                 nacar::MeasureRequest{
                     .width =
                         nacar::Constraint{.mode = nacar::MeasureMode::exactly,
                                           .points = 20.0F}}));
  CHECK(store->layouts() == before + 1U);
  const auto painted =
      extent.callback(extent.context,
                      nacar::scene::PaintExtentRequest{
                          .key = RESOURCE,
                          .bounds = nacar::Frame{.x = 0.0F,
                                                 .y = 0.0F,
                                                 .width = 20.0F,
                                                 .height = 20.0F}});
  REQUIRE(painted.has_value());
  CHECK(store->layouts() == before + 1U);
}

TEST_CASE("a measure repeats its size without laying out again after another "
          "width laid the text out",
          "[frame][text][cache]")
{
  auto store = makeStore();
  const auto font = addFont(*store, frameTextFontBytes(SANS_FILE));
  setTextOf(*store, nacar::frame::TextSpec{.resource = RESOURCE,
                                           .font = font,
                                           .sizeDp = SIZE_DP,
                                           .text = HOLA});
  const auto measure = store->measureOf(RESOURCE);
  const auto extent = store->extentOf(RESOURCE);
  const auto request = nacar::MeasureRequest{
      .width = nacar::Constraint{.mode = nacar::MeasureMode::exactly,
                                 .points = 20.0F}};
  const auto first = measuredBy(measure, request);
  const auto before = store->layouts();
  REQUIRE(extent
              .callback(extent.context,
                        nacar::scene::PaintExtentRequest{
                            .key = RESOURCE,
                            .bounds = nacar::Frame{.x = 0.0F,
                                                   .y = 0.0F,
                                                   .width = 60.0F,
                                                   .height = 20.0F}})
              .has_value());
  CHECK(store->layouts() == before + 1U);
  const auto again = measuredBy(measure, request);
  CHECK(store->layouts() == before + 1U);
  CHECK(again.width == first.width);
  CHECK(again.height == first.height);
}
