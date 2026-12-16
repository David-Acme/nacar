#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string_view>

namespace
{
using nacar::vm::ValueType;

constexpr auto HELLO = std::string_view{R"(export component Hello {
    Rect {
        inset: 0
        color: #F5F5F7
        radius: 12dp
    }
    Text {
        inset: 16dp
        text: "Hola, mundo"
        color: #1D1D1F
        fontSize: 20dp
    }
}
)"};
}

TEST_CASE(
    "the Hello example emits, verifies, loads and runs to its element tree "
    "and slot values",
    "[compiler-emit][hello]")
{
  const auto parsed = nacar::syntax::parse(HELLO);
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->diagnostics.empty());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.empty());
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  REQUIRE(emitted.has_value());
  const auto& program = *emitted;

  REQUIRE(program.slotTypes.size() == 20);
  REQUIRE(program.elements.size() == 3);
  CHECK(program.elements[0].catalogIndex == std::nullopt);
  CHECK(program.elements[0].parent == nacar::vm::NO_PARENT);
  CHECK(program.elements[0].firstSlot == 0);
  REQUIRE(program.elements[1].catalogIndex.has_value());
  CHECK(nacar::catalog::catalogElements()[*program.elements[1].catalogIndex]
            .name == "Rect");
  CHECK(program.elements[1].parent == 0);
  CHECK(program.elements[1].firstSlot == 5);
  REQUIRE(program.elements[2].catalogIndex.has_value());
  CHECK(nacar::catalog::catalogElements()[*program.elements[2].catalogIndex]
            .name == "Text");
  CHECK(program.elements[2].parent == 0);
  CHECK(program.elements[2].firstSlot == 12);

  CHECK(program.slotTypes[11] == ValueType::color);
  CHECK(program.slotTypes[17] == ValueType::string);
  CHECK(program.slotTypes[18] == ValueType::color);

  const auto bytes = nacar::vm::encodeBlob(program);
  REQUIRE(bytes.has_value());
  const auto decoded = nacar::vm::decodeBlob(*bytes);
  REQUIRE(decoded.has_value());
  CHECK(decoded->elements == program.elements);

  auto machine = nacar::vm::loadBlob(*bytes);
  REQUIRE(machine.has_value());
  (*machine)->start();

  const auto number = [&machine](std::uint32_t slot) {
    const auto value = (*machine)->number(slot);
    REQUIRE(value.has_value());
    return *value;
  };
  const auto color = [&machine](std::uint32_t slot) {
    const auto value = (*machine)->color(slot);
    REQUIRE(value.has_value());
    return *value;
  };

  CHECK(number(9) == 0);
  CHECK(number(10) == 12000000);
  CHECK(color(11) == 0xF5F5F7FF);
  CHECK(number(16) == 16000000);
  CHECK(color(18) == 0x1D1D1FFF);
  CHECK(number(19) == 20000000);
  const auto text = (*machine)->text(17);
  REQUIRE(text.has_value());
  CHECK(*text == "Hola, mundo");
}
