#include "bridge-text-store.hxx"
#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/bridge/bridge-errors.hxx"
#include "runtime/bridge/bridge.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"
#include "runtimeBridgeFonts.hxx"
#include "scene/scene.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-errors.hxx>
#include <optional>
#include <string_view>
#include <utility>

namespace
{
using nacar::bridge::Bridge;
using nacar::bridge::CreateParams;
using nacar::scene::Color;
using nacar::scene::Corners;
using nacar::scene::DisplayChanges;
using nacar::scene::NodeKind;
using nacar::scene::Scene;
using nacar::scene::Viewport;
using nacar::vm::Machine;

constexpr auto VIEWPORT = Viewport{.width = 100.0F, .height = 80.0F};

nacar::Result<std::unique_ptr<Machine>> loadText(std::string_view source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  REQUIRE(emitted.has_value());
  const auto bytes = nacar::vm::encodeBlob(*emitted);
  REQUIRE(bytes.has_value());
  return nacar::vm::loadBlob(*bytes);
}

Scene newScene()
{
  auto scene = Scene::create();
  REQUIRE(scene.has_value());
  return std::move(*scene);
}

struct SlotParams
{
  std::uint32_t element = 0;
  std::uint32_t local = 0;
};

std::uint32_t slotOf(const Machine& machine, SlotParams params)
{
  return machine.program().elements[params.element].firstSlot + params.local;
}

Color colourOf(std::uint32_t packed)
{
  return Color{.red = static_cast<std::uint8_t>(packed >> 24U),
               .green = static_cast<std::uint8_t>(packed >> 16U),
               .blue = static_cast<std::uint8_t>(packed >> 8U),
               .alpha = static_cast<std::uint8_t>(packed)};
}
}

TEST_CASE("the component root is the scene root and each element becomes one "
          "node, in tree order",
          "[runtime-bridge][create]")
{
  auto machine = loadText(R"(export component Card {
    Item {
        x: 1dp
        width: 10dp
        height: 10dp
        Rect {
            width: 4dp
            height: 4dp
            color: #112233FF
            radius: 2dp
        }
    }
    Toggle {
        width: 3dp
        height: 3dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());

  const auto root = bridge->nodeOf(0);
  const auto item = bridge->nodeOf(1);
  const auto rect = bridge->nodeOf(2);
  const auto toggle = bridge->nodeOf(3);
  REQUIRE(root.has_value());
  REQUIRE(item.has_value());
  REQUIRE(rect.has_value());
  REQUIRE(toggle.has_value());
  CHECK(*root == scene.root());

  const auto rootInfo = scene.info(*root);
  REQUIRE(rootInfo.has_value());
  CHECK(rootInfo->kind == NodeKind::group);
  CHECK(rootInfo->childCount == 2U);
  CHECK(rootInfo->firstChild == *item);
  CHECK(rootInfo->lastChild == *toggle);

  const auto itemInfo = scene.info(*item);
  REQUIRE(itemInfo.has_value());
  CHECK(itemInfo->kind == NodeKind::group);
  CHECK(itemInfo->parent == *root);
  CHECK(itemInfo->nextSibling == *toggle);
  CHECK(itemInfo->childCount == 1U);

  const auto rectInfo = scene.info(*rect);
  REQUIRE(rectInfo.has_value());
  CHECK(rectInfo->kind == NodeKind::rect);
  CHECK(rectInfo->parent == *item);
  CHECK(rectInfo->fill == std::optional<Color>{colourOf(0x112233FFU)});
  CHECK(rectInfo->corners ==
        std::optional<Corners>{Corners{.topLeft = 2.0F,
                                       .topRight = 2.0F,
                                       .bottomRight = 2.0F,
                                       .bottomLeft = 2.0F}});

  const auto toggleInfo = scene.info(*toggle);
  REQUIRE(toggleInfo.has_value());
  CHECK(toggleInfo->kind == NodeKind::group);
  CHECK(toggleInfo->hitTestable);
  CHECK(toggleInfo->parent == *root);
  CHECK(toggleInfo->fill == std::nullopt);
}

TEST_CASE("x and y place a child when its inset is not written",
          "[runtime-bridge][geometry]")
{
  auto machine = loadText(R"(export component Place {
    Rect {
        x: 5dp
        y: 7dp
        width: 10dp
        height: 4dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(*bridge->nodeOf(1));
  REQUIRE(info.has_value());
  CHECK(info->frame.x == 5.0F);
  CHECK(info->frame.y == 7.0F);
  CHECK(info->frame.width == 10.0F);
  CHECK(info->frame.height == 4.0F);
}

TEST_CASE(
    "an inset alone fills the parent less the inset, whatever x and y say",
    "[runtime-bridge][geometry]")
{
  auto machine = loadText(R"(export component Fill {
    Rect {
        x: 50dp
        y: 50dp
        inset: 10dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(*bridge->nodeOf(1));
  REQUIRE(info.has_value());
  CHECK(info->frame.x == 10.0F);
  CHECK(info->frame.y == 10.0F);
  CHECK(info->frame.width == 80.0F);
  CHECK(info->frame.height == 60.0F);
}

TEST_CASE("an inset with a width keeps the width and drops right in LTR",
          "[runtime-bridge][geometry]")
{
  auto machine = loadText(R"(export component Pinned {
    Rect {
        inset: 10dp
        width: 30dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(*bridge->nodeOf(1));
  REQUIRE(info.has_value());
  CHECK(info->frame.x == 10.0F);
  CHECK(info->frame.y == 10.0F);
  CHECK(info->frame.width == 30.0F);
  CHECK(info->frame.height == 60.0F);
}

TEST_CASE("a child with no written geometry sits at the origin with no size",
          "[runtime-bridge][geometry]")
{
  auto machine = loadText(R"(export component Empty {
    Rect {
        color: #112233FF
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto info = scene.info(*bridge->nodeOf(1));
  REQUIRE(info.has_value());
  CHECK(info->frame.x == 0.0F);
  CHECK(info->frame.y == 0.0F);
  CHECK(info->frame.width == 0.0F);
  CHECK(info->frame.height == 0.0F);
}

TEST_CASE("the root takes the viewport size, and its own width overrides it "
          "while its x is ignored",
          "[runtime-bridge][geometry]")
{
  auto machine = loadText(R"(export component Frame {
    Rect {
        inset: 0dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  const auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  const auto root = scene.info(scene.root());
  REQUIRE(root.has_value());
  CHECK(root->frame.width == 100.0F);
  CHECK(root->frame.height == 80.0F);

  auto sized = loadText(R"(export component Sized {
    x: 30dp
    width: 40dp
    Rect {
        inset: 0dp
    }
}
)");
  REQUIRE(sized.has_value());
  auto sizedScene = newScene();
  auto sizedStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  const auto sizedBridge = Bridge::create(CreateParams{.machine = **sized,
                                                       .scene = sizedScene,
                                                       .text = *sizedStore});
  REQUIRE(sizedBridge.has_value());
  REQUIRE(sizedScene.update(VIEWPORT).has_value());
  const auto sizedRoot = sizedScene.info(sizedScene.root());
  REQUIRE(sizedRoot.has_value());
  CHECK(sizedRoot->frame.x == 0.0F);
  CHECK(sizedRoot->frame.width == 40.0F);
  CHECK(sizedRoot->frame.height == 80.0F);
}

TEST_CASE("a child is placed inside its parent by the parent's own origin",
          "[runtime-bridge][geometry]")
{
  auto machine = loadText(R"(export component Nested {
    Item {
        x: 20dp
        y: 10dp
        width: 50dp
        height: 40dp
        Rect {
            x: 5dp
            width: 10dp
            height: 4dp
        }
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto rect = scene.info(*bridge->nodeOf(2));
  REQUIRE(rect.has_value());
  CHECK(rect->frame.x == 5.0F);
  CHECK(rect->bounds.x == 25.0F);
  CHECK(rect->bounds.y == 10.0F);
}

TEST_CASE("a host write moves only the node whose x it reaches",
          "[runtime-bridge][apply]")
{
  auto machine = loadText(R"(export component Live {
    in property amount: length
    Rect {
        id: first
        x: root.amount
        width: 4dp
        height: 4dp
    }
    Rect {
        id: second
        x: 9dp
        width: 4dp
        height: 4dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  auto consumer = 0;
  DisplayChanges changes{};
  scene.takeDisplayChanges(&consumer, changes);

  REQUIRE((**machine).begin().has_value());
  REQUIRE(
      (**machine)
          .writeLength(slotOf(**machine, SlotParams{.element = 0, .local = 5}),
                       12000000)
          .has_value());
  const auto committed = (**machine).commit();
  REQUIRE(committed.has_value());
  REQUIRE(bridge->apply(*committed).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  const auto first = bridge->nodeOf(1);
  const auto second = bridge->nodeOf(2);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  const auto firstInfo = scene.info(*first);
  const auto secondInfo = scene.info(*second);
  REQUIRE(firstInfo.has_value());
  REQUIRE(secondInfo.has_value());
  CHECK(firstInfo->frame.x == 12.0F);
  CHECK(secondInfo->frame.x == 9.0F);

  scene.takeDisplayChanges(&consumer, changes);
  REQUIRE(changes.nodes.size() == 1U);
  CHECK(changes.nodes.front() == *first);
}

TEST_CASE(
    "a host write to a fill changes the fill of its rect and nothing else",
    "[runtime-bridge][apply]")
{
  auto machine = loadText(R"(export component Tinted {
    in property tint: color
    Rect {
        id: first
        color: root.tint
        width: 4dp
        height: 4dp
    }
    Rect {
        id: second
        color: #00FF00FF
        width: 4dp
        height: 4dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  REQUIRE((**machine).begin().has_value());
  REQUIRE(
      (**machine)
          .writeColor(slotOf(**machine, SlotParams{.element = 0, .local = 5}),
                      0x0000FFFFU)
          .has_value());
  const auto committed = (**machine).commit();
  REQUIRE(committed.has_value());
  REQUIRE(bridge->apply(*committed).has_value());

  const auto first = scene.info(*bridge->nodeOf(1));
  const auto second = scene.info(*bridge->nodeOf(2));
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK(first->fill == std::optional<Color>{colourOf(0x0000FFFFU)});
  CHECK(second->fill == std::optional<Color>{colourOf(0x00FF00FFU)});
}

TEST_CASE("a toggle's state changes no node", "[runtime-bridge][apply]")
{
  auto machine = loadText(R"(export component Check {
    in property selected: bool
    Toggle {
        checked: root.selected
        width: 3dp
        height: 3dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  auto consumer = 0;
  DisplayChanges changes{};
  scene.takeDisplayChanges(&consumer, changes);

  REQUIRE((**machine).begin().has_value());
  REQUIRE(
      (**machine)
          .writeBool(slotOf(**machine, SlotParams{.element = 0, .local = 5}),
                     true)
          .has_value());
  const auto committed = (**machine).commit();
  REQUIRE(committed.has_value());
  REQUIRE(bridge->apply(*committed).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());

  scene.takeDisplayChanges(&consumer, changes);
  CHECK(changes.nodes.empty());
}

TEST_CASE("a program with two component roots is refused",
          "[runtime-bridge][create]")
{
  auto machine = loadText(R"(export component First {
    Rect {
        width: 4dp
    }
}

export component Second {
    Rect {
        width: 4dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  const auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE_FALSE(bridge.has_value());
  CHECK(nacar::is(bridge.error(), nacar::bridge_errors::MULTIPLE_ROOTS));
  CHECK(scene.nodeCount() == 1U);
}

TEST_CASE("a Text element is a text node whose string comes from state and "
          "is measured by the scene",
          "[runtime-bridge][text]")
{
  auto machine = loadText(R"(export component Label {
    in property label: string
    Text {
        text: root.label
        fontSize: 14dp
    }
}
)");
  REQUIRE(machine.has_value());
  const auto label = slotOf(**machine, SlotParams{.element = 0, .local = 5});
  REQUIRE((**machine).begin().has_value());
  REQUIRE((**machine).writeString(label, "Hola").has_value());
  REQUIRE((**machine).commit().has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  const auto node = bridge->nodeOf(1);
  REQUIRE(node.has_value());
  CHECK(scene.info(*node)->kind == NodeKind::text);
  CHECK(bridge->textWrites() == 1U);
  const auto before = scene.info(*node)->frame.width;
  REQUIRE(before > 0.0F);

  REQUIRE((**machine).begin().has_value());
  REQUIRE((**machine).writeString(label, "Hola mundo").has_value());
  const auto committed = (**machine).commit();
  REQUIRE(committed.has_value());
  REQUIRE(bridge->apply(*committed).has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  CHECK(bridge->textWrites() == 2U);
  CHECK(scene.info(*node)->frame.width > before);
}

TEST_CASE("a commit that writes the same text again calls setText zero times",
          "[runtime-bridge][text]")
{
  auto machine = loadText(R"(export component Label {
    in property label: string
    Text {
        text: root.label
        fontSize: 14dp
    }
}
)");
  REQUIRE(machine.has_value());
  const auto label = slotOf(**machine, SlotParams{.element = 0, .local = 5});
  REQUIRE((**machine).begin().has_value());
  REQUIRE((**machine).writeString(label, "Hola").has_value());
  REQUIRE((**machine).commit().has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  REQUIRE(scene.update(VIEWPORT).has_value());
  const auto writesBefore = bridge->textWrites();

  REQUIRE((**machine).begin().has_value());
  REQUIRE((**machine).writeString(label, "Hola").has_value());
  const auto committed = (**machine).commit();
  REQUIRE(committed.has_value());
  REQUIRE_FALSE(committed->empty());
  REQUIRE(bridge->apply(*committed).has_value());
  CHECK(bridge->textWrites() == writesBefore);

  const auto textSlot = slotOf(**machine, SlotParams{.element = 1, .local = 5});
  const auto reported = std::array<std::uint32_t, 1>{textSlot};
  REQUIRE(bridge->apply(reported).has_value());
  CHECK(bridge->textWrites() == writesBefore);
}

TEST_CASE("fontSize sets the measured height, and 14dp applies when it is not "
          "written",
          "[runtime-bridge][text]")
{
  const auto heightOf = [](std::string_view source) {
    auto machine = loadText(source);
    REQUIRE(machine.has_value());
    auto scene = newScene();
    auto textStore =
        nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
    auto bridge = Bridge::create(
        CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
    REQUIRE(bridge.has_value());
    REQUIRE(scene.update(VIEWPORT).has_value());
    const auto node = bridge->nodeOf(1);
    REQUIRE(node.has_value());
    return scene.info(*node)->frame.height;
  };
  const auto unset = heightOf(R"(export component Plain {
    Text {
        text: "Hola"
    }
}
)");
  const auto fourteen = heightOf(R"(export component Fourteen {
    Text {
        text: "Hola"
        fontSize: 14dp
    }
}
)");
  const auto twentyEight = heightOf(R"(export component TwentyEight {
    Text {
        text: "Hola"
        fontSize: 28dp
    }
}
)");
  CHECK(unset == fourteen);
  CHECK(twentyEight > fourteen);
}

TEST_CASE("a value the scene refuses removes every node the create made",
          "[runtime-bridge][create]")
{
  auto machine = loadText(R"(export component Shrunk {
    Rect {
        width: 4dp
    }
    Rect {
        width: -4dp
    }
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  const auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE_FALSE(bridge.has_value());
  CHECK(nacar::is(bridge.error(), nacar::layout_errors::INVALID_STYLE));
  CHECK(scene.nodeCount() == 1U);
  const auto root = scene.info(scene.root());
  REQUIRE(root.has_value());
  CHECK(root->childCount == 0U);
}

TEST_CASE("a state declared beside a visual root creates no scene node",
          "[runtime-bridge][state]")
{
  auto machine = loadText(R"(export component Main {
    Rect {
        width: 4dp
        height: 4dp
    }
}

state Counter {
    property a: length = 1dp
    property b: length = 2dp
    property c: length = 3dp
    property d: length = 4dp
    property e: length = 5dp
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  CHECK(scene.nodeCount() == 2U);
  REQUIRE(scene.update(VIEWPORT).has_value());
  const auto rect = scene.info(*bridge->nodeOf(1));
  REQUIRE(rect.has_value());
  CHECK(rect->frame.x == 0.0F);
  CHECK(rect->frame.y == 0.0F);
  CHECK(rect->frame.width == 4.0F);
  CHECK(rect->frame.height == 4.0F);
}

TEST_CASE("a program with a state renders the same scene as the program "
          "without it",
          "[runtime-bridge][state]")
{
  auto withState = loadText(R"(export component Main {
    Rect {
        width: 4dp
        height: 4dp
    }
}

state Counter {
    property a: length = 1dp
    property b: length = 2dp
}
)");
  REQUIRE(withState.has_value());
  auto withoutState = loadText(R"(export component Main {
    Rect {
        width: 4dp
        height: 4dp
    }
}
)");
  REQUIRE(withoutState.has_value());

  auto stateScene = newScene();
  auto stateStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto stateBridge = Bridge::create(CreateParams{.machine = **withState,
                                                 .scene = stateScene,
                                                 .text = *stateStore});
  REQUIRE(stateBridge.has_value());
  REQUIRE(stateScene.update(VIEWPORT).has_value());

  auto plainScene = newScene();
  auto plainStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto plainBridge = Bridge::create(CreateParams{.machine = **withoutState,
                                                 .scene = plainScene,
                                                 .text = *plainStore});
  REQUIRE(plainBridge.has_value());
  REQUIRE(plainScene.update(VIEWPORT).has_value());

  CHECK(stateScene.nodeCount() == plainScene.nodeCount());
  const auto stateRect = stateScene.info(*stateBridge->nodeOf(1));
  const auto plainRect = plainScene.info(*plainBridge->nodeOf(1));
  REQUIRE(stateRect.has_value());
  REQUIRE(plainRect.has_value());
  CHECK(stateRect->frame.x == plainRect->frame.x);
  CHECK(stateRect->frame.y == plainRect->frame.y);
  CHECK(stateRect->frame.width == plainRect->frame.width);
  CHECK(stateRect->frame.height == plainRect->frame.height);
}

TEST_CASE("a file whose only root is a state has no visual root and is refused",
          "[runtime-bridge][create]")
{
  auto machine = loadText(R"(state Counter {
    property a: length = 1dp
}
)");
  REQUIRE(machine.has_value());
  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  const auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE_FALSE(bridge.has_value());
  CHECK(nacar::is(bridge.error(), nacar::bridge_errors::NO_ROOT));
  CHECK(scene.nodeCount() == 1U);
}

namespace
{
constexpr auto LENGTH_TYPE = nacar::vm::ValueType::length;

nacar::Result<std::unique_ptr<Machine>>
loadProgram(const nacar::vm::Program& program)
{
  const auto bytes = nacar::vm::encodeBlob(program);
  REQUIRE(bytes.has_value());
  return nacar::vm::loadBlob(*bytes);
}
}

TEST_CASE("a state element of a hand-built program creates no node and reads "
          "no geometry from its slots",
          "[runtime-bridge][state]")
{
  auto program = nacar::vm::Program{};
  program.slotTypes.assign(10, LENGTH_TYPE);
  program.groups = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  program.elements = {nacar::vm::Element{.catalogIndex = std::nullopt,
                                         .parent = nacar::vm::NO_PARENT,
                                         .firstSlot = 0},
                      nacar::vm::Element{.catalogIndex = std::nullopt,
                                         .parent = 0,
                                         .firstSlot = 5,
                                         .role =
                                             nacar::vm::ElementRole::state}};
  auto machine = loadProgram(program);
  REQUIRE(machine.has_value());
  REQUIRE((*machine)->begin().has_value());
  for (auto slot = std::uint32_t{5}; slot < 10; ++slot) {
    REQUIRE(
        (*machine)
            ->writeLength(slot, static_cast<std::int64_t>(slot - 4) * 1000000)
            .has_value());
  }
  REQUIRE((*machine)->commit().has_value());

  auto scene = newScene();
  auto textStore =
      nacar::test::makeBridgeStore(nacar::test::runtimeBridgeFonts());
  auto bridge = Bridge::create(
      CreateParams{.machine = **machine, .scene = scene, .text = *textStore});
  REQUIRE(bridge.has_value());
  CHECK(scene.nodeCount() == 1U);
  const auto stateNode = bridge->nodeOf(1);
  REQUIRE_FALSE(stateNode.has_value());
  CHECK(nacar::is(stateNode.error(), nacar::bridge_errors::NO_NODE));
}
