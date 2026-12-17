#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/vm/program.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::Result;
using nacar::vm::Instruction;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;

Result<Program> emitText(std::string_view source)
{
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  return nacar::emit::emitProgram(*parsed, *checked);
}

std::string instructionText(const Program& program, const Instruction& item)
{
  switch (item.opcode) {
    case Opcode::pushConstant: {
      const auto& constant = program.constants[item.operand];
      const auto value = constant.type == ValueType::string
                             ? "\"" + constant.text + "\""
                             : std::to_string(constant.number);
      return "push " + std::string{nacar::vm::nameOf(constant.type)} + " " +
             value;
    }
    case Opcode::load:
      return "load s" + std::to_string(item.operand);
    case Opcode::jump:
    case Opcode::jumpIfFalse:
      return std::string{nacar::vm::mnemonicOf(item.opcode)} + " @" +
             std::to_string(item.operand / 8);
    default:
      return std::string{nacar::vm::mnemonicOf(item.opcode)} + "." +
             std::string{nacar::vm::nameOf(item.type)};
  }
}

std::string listing(const Program& program)
{
  auto text = std::string{};
  for (auto index = std::size_t{0}; index < program.bindings.size(); ++index) {
    const auto& binding = program.bindings[index];
    text += "b" + std::to_string(index) + " s" +
            std::to_string(binding.target) + ":";
    for (auto code = binding.codeBegin;
         code < binding.codeBegin + binding.codeCount; ++code) {
      text += " [" + instructionText(program, program.code[code]) + "]";
    }
    text += '\n';
  }
  return text;
}

std::string errorCode(const Result<Program>& emitted)
{
  REQUIRE_FALSE(emitted.has_value());
  return std::string{emitted.error().definition->code};
}
}

TEST_CASE("a plain assignment lowers to one typed push and a store to its slot",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Card {
    width: 10dp
    height: 4dp
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) == "b0 s2: [push length 10000000]\n"
                             "b1 s3: [push length 4000000]\n");
  CHECK(emitted->slotTypes.size() == 5);
  CHECK(emitted->groups.size() == 5);
}

TEST_CASE("a zero literal takes the unit of the slot it is stored in",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Zero {
    width: 0
    animate width with 1s
    property delay: duration = 0
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) == "b0 s2: [push length 0]\n"
                             "b1 s5: [push duration 0]\n");
}

TEST_CASE("the operators of the checker table lower to typed opcodes",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Ops {
    in property wide: length
    in property flag: bool
    width: wide + 2dp
    height: -wide * 0
    property label: string = "a" + "b"
    property known: bool = flag == true
    property small: bool = wide < 3dp
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) ==
        "b0 s2: [load s5] [push length 2000000] [add.length]\n"
        "b1 s3: [load s5] [neg.length] [push length 0] [mul.length]\n"
        "b2 s7: [push string \"a\"] [push string \"b\"] [concat.string]\n"
        "b3 s8: [load s6] [push bool 1] [eq.bool]\n"
        "b4 s9: [load s5] [push length 3000000] [lt.length]\n");
}

TEST_CASE("a conditional and a when block lower to a forward jump pair",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Gate {
    in property enabled: bool
    width: enabled ? 1dp : 0
    when !enabled {
        inset: 2dp
    }
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) ==
        "b0 s2: [load s5] [jumpfalse @4] [push length 1000000] [jump @5] "
        "[push length 0]\n"
        "b1 s4: [load s5] [not.bool] [jumpfalse @10] [push length 2000000] "
        "[jump @11] [push length 0]\n");
}

TEST_CASE("equal constants share one pool entry", "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Shared {
    width: 1dp
    height: 1dp
    inset: 1dp
}
)");
  REQUIRE(emitted.has_value());
  CHECK(emitted->constants.size() == 1);
  CHECK(emitted->bindings.size() == 3);
}

TEST_CASE("a handler binding is refused until calls are built",
          "[compiler-emit][errors]")
{
  const auto emitted = emitText(R"(export component Button {
    callback pressed()
    Toggle {
        onToggled: root.pressed()
    }
}
)");
  CHECK(errorCode(emitted) == "emit.handler-binding");
}

TEST_CASE("a read of an imported value is refused as an opaque read",
          "[compiler-emit][errors]")
{
  const auto emitted = emitText(R"(import nacar.ui { gap }
export component Card {
    width: gap
}
)");
  CHECK(errorCode(emitted) == "emit.opaque-read");
}

TEST_CASE("a write to an imported element is refused",
          "[compiler-emit][errors]")
{
  const auto emitted = emitText(R"(import nacar.ui { Chart }
export component Card {
    Chart {
        width: 1dp
    }
}
)");
  CHECK(errorCode(emitted) == "emit.opaque-write");
}

TEST_CASE("a property of an unsupported type is refused",
          "[compiler-emit][errors]")
{
  const auto emitted = emitText(R"(export component Clock {
    property clock: instant
}
)");
  CHECK(errorCode(emitted) == "emit.unsupported-type");
}

TEST_CASE("a source with checker errors is refused before lowering",
          "[compiler-emit][errors]")
{
  const auto emitted = emitText(R"(export component Bad {
    width: 1
}
)");
  CHECK(errorCode(emitted) == "emit.checker-errors");
}

TEST_CASE("two initializers that bind one storage group are refused",
          "[compiler-emit][errors]")
{
  const auto emitted = emitText(R"(export component Both {
    property a: bool = true
    property b: bool = false
    a <=> b
}
)");
  CHECK(errorCode(emitted) == "emit.duplicate-writer");
}

TEST_CASE("an initializer superseded by an assignment is not lowered",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Override {
    property a: length = 1dp
    a: 2dp
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) == "b0 s5: [push length 2000000]\n");
}

TEST_CASE("a dependency list names the slot of every property read",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Deps {
    in property padding: length
    property extra: length = padding + 1dp
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->bindings.size() == 1);
  const auto& binding = emitted->bindings[0];
  CHECK(binding.dependencyCount == 1);
  CHECK(emitted->dependencies[binding.dependencyBegin] == 5);
}

TEST_CASE("the slot limit is accepted at MAX_SLOTS and refused one above",
          "[compiler-emit][errors]")
{
  const auto wide = [](std::size_t count) {
    auto source = std::string{"export component Wide {\n"};
    for (std::size_t index = 0; index < count; ++index) {
      source += "    in property p" + std::to_string(index) + ": length\n";
    }
    return source + "}\n";
  };
  const auto base = emitText(wide(0));
  REQUIRE(base.has_value());
  const auto room = nacar::vm::MAX_SLOTS - base->slotTypes.size();
  const auto fits = emitText(wide(room));
  REQUIRE(fits.has_value());
  CHECK(fits->slotTypes.size() == nacar::vm::MAX_SLOTS);
  CHECK(errorCode(emitText(wide(room + 1))) == "emit.too-large");
}

TEST_CASE("an opaque member read inside any operator is refused",
          "[compiler-emit][errors]")
{
  const auto prelude = std::string{R"(import nacar.ui { Chart }
export component Dash {
    in property enabled: bool
    Chart {
        id: graph
    }
)"};
  const auto bodies = std::vector<std::string>{
      "    property value: length = graph.size + 1dp\n",
      "    property value: length = 1dp + graph.size\n",
      "    property value: length = graph.size - 1dp\n",
      "    property value: length = 1dp - graph.size\n",
      "    property value: length = graph.size * 0\n",
      "    property value: length = 0 * graph.size\n",
      "    property value: length = -graph.size\n",
      "    property value: length = (graph.size)\n",
      "    property value: length = enabled ? graph.size : 0\n",
      "    property value: length = enabled ? 1dp : graph.size\n",
      "    property flag: bool = graph.size < 1dp\n",
      "    property flag: bool = graph.size <= 1dp\n",
      "    property flag: bool = graph.size > 1dp\n",
      "    property flag: bool = graph.size >= 1dp\n",
      "    property flag: bool = graph.size == 1dp\n",
      "    property flag: bool = graph.size != 1dp\n",
      "    property flag: bool = !(graph.size < 1dp)\n",
      "    property flag: bool = enabled && graph.size < 1dp\n",
      "    property flag: bool = enabled || graph.size < 1dp\n",
      "    when graph.size < 1dp {\n        width: 1dp\n    }\n"};
  for (const auto& body : bodies) {
    CAPTURE(body);
    CHECK(errorCode(emitText(prelude + body + "}\n")) == "emit.opaque-read");
  }
}

TEST_CASE("text with syntax errors is refused before lowering",
          "[compiler-emit][errors]")
{
  const auto parsed =
      nacar::syntax::parse("export component Broken {\n    width: \n}\n");
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  CHECK(errorCode(nacar::emit::emitProgram(*parsed, *checked)) ==
        "emit.parse-errors");
}

TEST_CASE("an opaque read under negation, a conditional or a boolean operator "
          "is refused",
          "[compiler-emit][errors]")
{
  const auto prelude = std::string{R"(import nacar.ui { Chart }
export component Dash {
    in property enabled: bool
    Chart {
        id: graph
    }
)"};
  const auto bodies = std::vector<std::string>{
      "    property value: length = -(enabled ? graph.size : 1dp)\n",
      "    property value: length = -(enabled ? 1dp : graph.size)\n",
      "    property value: length = -(graph.size + 1dp)\n",
      "    property value: length = -(1dp + graph.size)\n",
      "    property value: length = -graph.size\n",
      "    property value: length = graph.size\n",
      "    property value: length = (graph.size < 1dp) ? 1dp : 2dp\n",
      "    property value: length = enabled ? 1dp : graph.size\n",
      "    property flag: bool = enabled && !(graph.size < 1dp)\n",
      "    property flag: bool = !(graph.size < 1dp) && enabled\n",
      "    property flag: bool = enabled || !(graph.size < 1dp)\n",
      "    property flag: bool = !(graph.size < 1dp) || enabled\n",
      "    property flag: bool = enabled == !(graph.size < 1dp)\n",
      "    property flag: bool = !(graph.size < 1dp) == enabled\n",
      "    property flag: bool = enabled != !(graph.size < 1dp)\n",
      "    property flag: bool = !(graph.size < 1dp) != enabled\n",
      "    property flag: bool = enabled ? !(graph.size < 1dp) : true\n",
      "    property flag: bool = enabled ? true : !(graph.size < 1dp)\n",
      "    property flag: bool = (!enabled) && (graph.size < 1dp)\n"};
  for (const auto& body : bodies) {
    CAPTURE(body);
    CHECK(errorCode(emitText(prelude + body + "}\n")) == "emit.opaque-read");
  }
}

TEST_CASE("a call in a value is refused by the checker before lowering",
          "[compiler-emit][errors]")
{
  const auto parsed = nacar::syntax::parse(R"(export component Card {
    callback ping()
    width: ping()
}
)");
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.size() == 1);
  CHECK(std::string{checked->diagnostics.front().code->code} ==
        "check.not-callable");
  CHECK(errorCode(nacar::emit::emitProgram(*parsed, *checked)) ==
        "emit.checker-errors");
}

TEST_CASE(
    "a backslash escape in a string literal is kept as the escaped character",
    "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Quote {
    property quoted: string = "a\"b"
    property slash: string = "a\\"
}
)");
  REQUIRE(emitted.has_value());
  const auto holds = [&](std::string_view text) {
    return std::any_of(emitted->constants.begin(), emitted->constants.end(),
                       [&](const auto& constant) {
                         return constant.text == text;
                       });
  };
  CHECK(holds("a\"b"));
  CHECK(holds("a\\"));
}

TEST_CASE("an imported value or an opaque member chain under negation is "
          "refused as an opaque read",
          "[compiler-emit][errors]")
{
  const auto prelude = std::string{R"(import nacar.ui { Chart, gap }
export component Dash {
    in property enabled: bool
    Chart {
        id: graph
    }
)"};
  const auto bodies = std::vector<std::string>{
      "    width: -gap\n",
      "    width: gap.x\n",
      "    width: graph.size.x\n",
      "    width: graph.nosuch\n",
      "    property value: length = -((graph.size < 1dp) ? 1dp : 2dp)\n",
      "    property value: length = 1dp + ((graph.size < 1dp) ? 1dp : 2dp)\n",
      "    property flag: bool = ((graph.size < 1dp) ? 1dp : 2dp) < 3dp\n",
      "    property flag: bool = ((graph.size < 1dp) ? 1dp : 2dp) == 3dp\n",
      R"(    property text: string = "a" + ((graph.size < 1dp) ? "x" : "y")
)",
      "    when enabled {\n        width: graph.size\n    }\n"};
  for (const auto& body : bodies) {
    CAPTURE(body);
    CHECK(errorCode(emitText(prelude + body + "}\n")) == "emit.opaque-read");
  }
}

TEST_CASE("a catalog property read inside its own element is emitted",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Card {
    Rect {
        width: 1dp
        height: width
    }
}
)");
  REQUIRE(emitted.has_value());
  CHECK(emitted->bindings.size() == 2);
}

TEST_CASE(
    "the checker rejects the shapes that the emitter cannot resolve or type",
    "[compiler-emit][errors]")
{
  const auto checkerCodes = [](std::string_view source) {
    const auto parsed = nacar::syntax::parse(source);
    REQUIRE(parsed.has_value());
    const auto checked = nacar::check::check(*parsed);
    REQUIRE(checked.has_value());
    auto codes = std::vector<std::string>{};
    for (const auto& diagnostic : checked->diagnostics) {
      codes.emplace_back(diagnostic.code->code);
    }
    return codes;
  };
  CHECK(checkerCodes(R"(component Inner {
    width: 1dp
}
export component Card {
    width: Inner
}
)") == std::vector<std::string>{"check.not-a-value"});
  CHECK(checkerCodes(R"(export component Card {
    width: nope.x
}
)") == std::vector<std::string>{"check.unknown-name"});
  CHECK(checkerCodes(R"(export component Card {
    in property enabled: bool
    property flag: bool = enabled ? true : "a"
}
)") == std::vector<std::string>{"check.type-mismatch"});
}

TEST_CASE("constants above MAX_CONSTANTS are refused after lowering",
          "[compiler-emit][errors][limits]")
{
  auto source = std::string{"export component Many {\n"};
  for (auto index = 0; index < 32769; ++index) {
    source += "    property p" + std::to_string(index) +
              ": length = " + std::to_string(2 * index) + "dp + " +
              std::to_string(2 * index + 1) + "dp\n";
  }
  source += "}\n";
  CHECK(errorCode(emitText(source)) == "emit.too-large");
}

TEST_CASE("instructions above MAX_CODE_INSTRUCTIONS are refused after lowering",
          "[compiler-emit][errors][limits]")
{
  const auto terms = std::string{
      "1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp+1dp"};
  auto source = std::string{"export component Long {\n"};
  for (auto index = 0; index < 34000; ++index) {
    source +=
        "    property p" + std::to_string(index) + ": length = " + terms + "\n";
  }
  source += "}\n";
  CHECK(errorCode(emitText(source)) == "emit.too-large");
}

TEST_CASE(
    "sums nested deeper than the parser allows are refused before lowering",
    "[compiler-emit][errors][limits]")
{
  const auto nested = [](int depth) {
    std::string text =
        "export component Deep {\n    property value: length = 1dp";
    for (int level = 0; level < depth; ++level) {
      text += " + (1dp";
    }
    for (int level = 0; level < depth; ++level) {
      text += ')';
    }
    return text + "\n}\n";
  };
  CHECK(emitText(nested(40)).has_value());
  CHECK(errorCode(emitText(nested(64))) == "emit.parse-errors");
}

TEST_CASE("the checker rejects the bindings the emitter would refuse by type",
          "[compiler-emit][errors]")
{
  const auto checkerCodes = [](std::string_view source) {
    const auto parsed = nacar::syntax::parse(source);
    REQUIRE(parsed.has_value());
    const auto checked = nacar::check::check(*parsed);
    REQUIRE(checked.has_value());
    auto codes = std::vector<std::string>{};
    for (const auto& diagnostic : checked->diagnostics) {
      codes.emplace_back(diagnostic.code->code);
    }
    return codes;
  };
  CHECK(checkerCodes(R"(export component Card {
    in property enabled: bool
    width: enabled
}
)") == std::vector<std::string>{"check.type-mismatch"});
  CHECK(checkerCodes(R"(export component Card {
    property flag: bool = 0
}
)") == std::vector<std::string>{"check.type-mismatch"});
  CHECK(checkerCodes(R"(export component Card {
    property flag: bool = 1dp + 1dp
}
)") == std::vector<std::string>{"check.type-mismatch"});
  CHECK(checkerCodes(R"(export component Card {
    property text: string = -"a"
}
)") == std::vector<std::string>{"check.type-mismatch"});
  CHECK(checkerCodes(R"(export component Card {
    width: 5
}
)") == std::vector<std::string>{"check.missing-unit"});
  CHECK(checkerCodes(R"(export component Card {
    Rect {
        id: r
    }
    width: r.nosuch
}
)") == std::vector<std::string>{"check.unknown-property"});
}

TEST_CASE("colour literals push packed colours and equality compares colours",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Paint {
    in property fill: color
    property stroke: color = #1D1D1F
    property same: bool = fill == stroke
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) == "b0 s6: [push color 488447999]\n"
                             "b1 s7: [load s5] [load s6] [eq.color]\n");
  CHECK(emitted->constants[0].number == 0x1D1D1FFF);
}

TEST_CASE(
    "the element table lists a root and its catalog children in pre-order",
    "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Card {
    property title: string = "x"
    Rect {
        width: 1dp
    }
    Text {
        text: "Hola"
    }
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 3);
  CHECK(emitted->elements[0].catalogIndex == std::nullopt);
  CHECK(emitted->elements[0].parent == nacar::vm::NO_PARENT);
  CHECK(emitted->elements[0].firstSlot == 0);
  CHECK(emitted->elements[1].catalogIndex == std::optional<std::uint32_t>{1});
  CHECK(emitted->elements[1].parent == 0);
  CHECK(emitted->elements[1].firstSlot == 6);
  CHECK(emitted->elements[2].catalogIndex == std::optional<std::uint32_t>{3});
  CHECK(emitted->elements[2].parent == 0);
  CHECK(emitted->elements[2].firstSlot == 13);
}

TEST_CASE(
    "a nested component instance expands its component under the instance",
    "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Badge {
    in property label: string
    out property count: length = 0
    Rect {
        id: tag
        width: 4dp
    }
}

export component Host {
    Badge {
        id: badge
        label: "new"
    }
    width: badge.count
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 5);
  CHECK(emitted->elements[0].parent == nacar::vm::NO_PARENT);
  CHECK(emitted->elements[0].firstSlot == 0);
  CHECK(emitted->elements[1].catalogIndex == std::optional<std::uint32_t>{1});
  CHECK(emitted->elements[1].parent == 0);
  CHECK(emitted->elements[1].firstSlot == 7);
  CHECK(emitted->elements[2].catalogIndex == std::nullopt);
  CHECK(emitted->elements[2].parent == nacar::vm::NO_PARENT);
  CHECK(emitted->elements[2].firstSlot == 14);
  CHECK(emitted->elements[3].catalogIndex == std::nullopt);
  CHECK(emitted->elements[3].parent == 2);
  CHECK(emitted->elements[3].firstSlot == 19);
  CHECK(emitted->elements[4].catalogIndex == std::optional<std::uint32_t>{1});
  CHECK(emitted->elements[4].parent == 3);
  CHECK(emitted->elements[4].firstSlot == 26);
  CHECK(emitted->slotTypes.size() == 33);
  CHECK(emitted->bindings.size() == 5);
}

TEST_CASE("an expanded child reads the instance's own property, not its slot "
          "neighbour",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Badge {
    in property label: length = 3dp
    Rect {
        width: label
    }
}

export component Host {
    Badge {
        label: 9dp
    }
}
)");
  REQUIRE(emitted.has_value());
  CHECK(listing(*emitted) == "b0 s5: [push length 3000000]\n"
                             "b1 s8: [load s5]\n"
                             "b2 s23: [push length 9000000]\n"
                             "b3 s26: [load s23]\n");
}

TEST_CASE("a recursive component instance is refused before it expands",
          "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Loop {
    Loop {
    }
}
)");
  CHECK(errorCode(emitted) == "emit.recursive-instance");
}

TEST_CASE("a two-way colour alias is represented by its right-hand side",
          "[compiler-emit][lowering]")
{
  SECTION("a Rect on the right takes the Rect default")
  {
    const auto emitted = emitText(R"(export component Paint {
    Text {
        id: label
        color <=> box.color
    }
    Rect {
        id: box
    }
}
)");
    REQUIRE(emitted.has_value());
    CHECK(emitted->groups[11] == 19);
    CHECK(emitted->groups[19] == 19);
  }
  SECTION("a Text on the right takes the Text default")
  {
    const auto emitted = emitText(R"(export component Paint {
    Rect {
        id: box
        color <=> label.color
    }
    Text {
        id: label
    }
}
)");
    REQUIRE(emitted.has_value());
    CHECK(emitted->groups[11] == 18);
    CHECK(emitted->groups[18] == 18);
  }
}

TEST_CASE("an initializer on the right of a two-way colour alias is a checker "
          "duplicate",
          "[compiler-emit][lowering]")
{
  const auto parsed = nacar::syntax::parse(R"(export component Tint {
    Rect {
        id: box
        color: #112233FF
    }
    Text {
        id: label
        color <=> box.color
    }
}
)");
  REQUIRE(parsed.has_value());
  const auto verdict = nacar::check::check(*parsed);
  REQUIRE(verdict.has_value());
  REQUIRE(verdict->diagnostics.size() == 1);
  CHECK(std::string{verdict->diagnostics[0].code->code} ==
        "check.duplicate-binding");
}

TEST_CASE(
    "catalog colours that share a two-way binding and a default are emitted",
    "[compiler-emit][lowering]")
{
  const auto emitted = emitText(R"(export component Paint {
    Rect {
        id: box
    }
    Rect {
        id: other
        color <=> box.color
    }
}
)");
  REQUIRE(emitted.has_value());
  CHECK(emitted->elements.size() == 3);
}

TEST_CASE("an element's explicit mask holds the properties its program writes",
          "[compiler-emit][mask]")
{
  const auto emitted = emitText(R"(export component Box {
    Rect {
        inset: 0
        color: #FFFFFF
        radius: 4dp
    }
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 2);
  CHECK(emitted->elements[0].explicitMask == 0);
  CHECK(emitted->elements[1].explicitMask == 0x70);
}

TEST_CASE("a component root's written geometry is explicit, its unwritten "
          "geometry is not",
          "[compiler-emit][mask]")
{
  const auto emitted = emitText(R"(export component Frame {
    x: 2dp
    height: 9dp
    Rect {
        inset: 0
    }
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 2);
  CHECK(emitted->elements[0].explicitMask == 0x09);
  CHECK(emitted->elements[1].explicitMask == 0x10);
}

TEST_CASE("both sides of a two-way binding are explicit",
          "[compiler-emit][mask]")
{
  const auto emitted = emitText(R"(export component Link {
    Rect {
        id: first
    }
    Rect {
        id: second
        height <=> first.height
    }
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 3);
  CHECK(emitted->elements[1].explicitMask == 0x08);
  CHECK(emitted->elements[2].explicitMask == 0x08);
}

TEST_CASE("a state component's written properties set no geometry bit",
          "[compiler-emit][mask]")
{
  const auto emitted = emitText(R"(state Counter {
    property total: length = 0
    property doubled: length = total + total
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 1);
  CHECK(emitted->elements[0].explicitMask == 0);
}

TEST_CASE("an instance's mask holds its Item properties the host writes, and "
          "a declared property has no bit",
          "[compiler-emit][mask]")
{
  const auto emitted = emitText(R"(export component Badge {
    in property label: length = 3dp
    Rect {
        width: label
    }
}

export component Host {
    Badge {
        label: 9dp
        y: 4dp
    }
}
)");
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->elements.size() == 5);
  CHECK(emitted->elements[1].explicitMask == 0x04);
  CHECK(emitted->elements[2].explicitMask == 0);
  CHECK(emitted->elements[3].explicitMask == 0x02);
  CHECK(emitted->elements[4].explicitMask == 0x04);
}
