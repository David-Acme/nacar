#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/vm/program.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/base/error/result.hxx>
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
