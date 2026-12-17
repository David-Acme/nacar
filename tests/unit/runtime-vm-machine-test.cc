#include "runtime/reactive/reactive-errors.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::vm::BindingSpec;
using nacar::vm::Constant;
using nacar::vm::Element;
using nacar::vm::encodeBlob;
using nacar::vm::Instruction;
using nacar::vm::loadBlob;
using nacar::vm::Machine;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;
namespace vm_errors = nacar::vm_errors;
namespace runtime_errors = nacar::runtime_errors;

constexpr auto LENGTH = ValueType::length;
constexpr auto BOOLEAN = ValueType::boolean;
constexpr auto STRING = ValueType::string;
constexpr auto COLOR = ValueType::color;
constexpr auto LARGEST = std::numeric_limits<std::int64_t>::max();
constexpr auto SMALLEST = std::numeric_limits<std::int64_t>::min();

Instruction op(Opcode opcode, ValueType type, std::uint32_t operand = 0)
{
  return Instruction{.opcode = opcode, .type = type, .operand = operand};
}

Constant number(ValueType type, std::int64_t value)
{
  return Constant{.type = type, .number = value, .text = {}};
}

Constant text(std::string value)
{
  return Constant{.type = STRING, .number = 0, .text = std::move(value)};
}

std::unique_ptr<Machine> loadOrFail(const Program& program)
{
  const auto bytes = encodeBlob(program);
  REQUIRE(bytes.has_value());
  auto machine = loadBlob(*bytes);
  REQUIRE(machine.has_value());
  return std::move(*machine);
}

Program oneBinding(ValueType resultType, std::vector<Constant> constants,
                   std::vector<Instruction> code)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {resultType};
  program.groups = {0};
  const auto count = static_cast<std::uint32_t>(code.size());
  program.constants = std::move(constants);
  program.code = std::move(code);
  program.bindings = {BindingSpec{.target = 0,
                                  .codeBegin = 0,
                                  .codeCount = count,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 0}};
  return program;
}

std::int64_t binaryOf(ValueType resultType, Opcode opcode,
                      ValueType operandType, std::int64_t left,
                      std::int64_t right)
{
  auto machine = loadOrFail(
      oneBinding(resultType,
                 {number(operandType, left), number(operandType, right)},
                 {op(Opcode::pushConstant, operandType, 0),
                  op(Opcode::pushConstant, operandType, 1),
                  op(opcode, operandType)}));
  const auto value = machine->number(0);
  REQUIRE(value.has_value());
  return *value;
}

std::int64_t lengthBinary(Opcode opcode, std::int64_t left, std::int64_t right)
{
  return binaryOf(LENGTH, opcode, LENGTH, left, right);
}

std::int64_t negateLength(std::int64_t value)
{
  auto machine = loadOrFail(oneBinding(LENGTH, {number(LENGTH, value)},
                                       {op(Opcode::pushConstant, LENGTH, 0),
                                        op(Opcode::negate, LENGTH)}));
  const auto result = machine->number(0);
  REQUIRE(result.has_value());
  return *result;
}

Program sumProgram()
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {LENGTH, LENGTH, LENGTH};
  program.groups = {0, 1, 2};
  program.constants = {number(LENGTH, 4), number(LENGTH, 2)};
  program.code = {op(Opcode::load, LENGTH, 0),
                  op(Opcode::pushConstant, LENGTH, 1),
                  op(Opcode::multiply, LENGTH),
                  op(Opcode::load, LENGTH, 1),
                  op(Opcode::add, LENGTH),
                  op(Opcode::pushConstant, LENGTH, 0)};
  program.bindings = {BindingSpec{.target = 2,
                                  .codeBegin = 0,
                                  .codeCount = 5,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 2},
                      BindingSpec{.target = 0,
                                  .codeBegin = 5,
                                  .codeCount = 1,
                                  .dependencyBegin = 2,
                                  .dependencyCount = 0}};
  program.dependencies = {0, 1};
  return program;
}
}

TEST_CASE("addition saturates at the largest length",
          "[runtime-vm][interpreter]")
{
  CHECK(lengthBinary(Opcode::add, 2, 3) == 5);
  CHECK(lengthBinary(Opcode::add, LARGEST, 1) == LARGEST);
  CHECK(lengthBinary(Opcode::add, SMALLEST, -1) == SMALLEST);
}

TEST_CASE("subtraction saturates on both sides", "[runtime-vm][interpreter]")
{
  CHECK(lengthBinary(Opcode::subtract, 7, 10) == -3);
  CHECK(lengthBinary(Opcode::subtract, SMALLEST, 1) == SMALLEST);
  CHECK(lengthBinary(Opcode::subtract, -1, SMALLEST) == LARGEST);
}

TEST_CASE("multiplication saturates and keeps the sign",
          "[runtime-vm][interpreter]")
{
  CHECK(lengthBinary(Opcode::multiply, -3, 4) == -12);
  CHECK(lengthBinary(Opcode::multiply, LARGEST, 0) == 0);
  CHECK(lengthBinary(Opcode::multiply, SMALLEST, 1) == SMALLEST);
  CHECK(lengthBinary(Opcode::multiply, LARGEST, 2) == LARGEST);
  CHECK(lengthBinary(Opcode::multiply, SMALLEST, -1) == LARGEST);
  CHECK(lengthBinary(Opcode::multiply, SMALLEST, 2) == SMALLEST);
  CHECK(lengthBinary(Opcode::multiply, 3037000499, 3037000499) ==
        9223372030926249001);
  CHECK(lengthBinary(Opcode::multiply, 3037000500, 3037000500) == LARGEST);
}

TEST_CASE("division truncates toward zero and divides by zero to zero",
          "[runtime-vm][interpreter]")
{
  CHECK(lengthBinary(Opcode::divide, 7, 2) == 3);
  CHECK(lengthBinary(Opcode::divide, -7, 2) == -3);
  CHECK(lengthBinary(Opcode::divide, 7, 0) == 0);
  CHECK(lengthBinary(Opcode::divide, SMALLEST, -1) == LARGEST);
}

TEST_CASE("negation saturates at the smallest length",
          "[runtime-vm][interpreter]")
{
  CHECK(negateLength(5) == -5);
  CHECK(negateLength(SMALLEST) == LARGEST);
}

TEST_CASE("ordering and equality on lengths produce booleans",
          "[runtime-vm][interpreter]")
{
  CHECK(binaryOf(BOOLEAN, Opcode::less, LENGTH, 1, 2) == 1);
  CHECK(binaryOf(BOOLEAN, Opcode::lessEqual, LENGTH, 2, 2) == 1);
  CHECK(binaryOf(BOOLEAN, Opcode::greater, LENGTH, 2, 2) == 0);
  CHECK(binaryOf(BOOLEAN, Opcode::greaterEqual, LENGTH, 3, 2) == 1);
  CHECK(binaryOf(BOOLEAN, Opcode::equal, LENGTH, 4, 4) == 1);
  CHECK(binaryOf(BOOLEAN, Opcode::notEqual, LENGTH, 4, 4) == 0);
}

TEST_CASE("string concatenation and equality", "[runtime-vm][interpreter]")
{
  auto concatenated =
      loadOrFail(oneBinding(STRING, {text("ab"), text("c")},
                            {op(Opcode::pushConstant, STRING, 0),
                             op(Opcode::pushConstant, STRING, 1),
                             op(Opcode::concatenate, STRING)}));
  const auto value = concatenated->text(0);
  REQUIRE(value.has_value());
  CHECK(*value == "abc");

  auto equal = loadOrFail(oneBinding(BOOLEAN, {text("ab"), text("ab")},
                                     {op(Opcode::pushConstant, STRING, 0),
                                      op(Opcode::pushConstant, STRING, 1),
                                      op(Opcode::equal, STRING)}));
  const auto same = equal->number(0);
  REQUIRE(same.has_value());
  CHECK(*same == 1);
}

TEST_CASE("derived values are computed in dependency order when the blob loads",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  const auto first = machine->number(0);
  const auto second = machine->number(2);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK(*first == 4);
  CHECK(*second == 8);
}

TEST_CASE("commit recomputes dependents and reports changed slots",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeLength(1, 5).has_value());
  const auto changed = machine->commit();
  REQUIRE(changed.has_value());
  CHECK(std::vector<std::uint32_t>(changed->begin(), changed->end()) ==
        std::vector<std::uint32_t>{1, 2});
  const auto value = machine->number(2);
  REQUIRE(value.has_value());
  CHECK(*value == 13);
}

TEST_CASE("an unchanged derived value is not reported", "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeLength(1, 0).has_value());
  const auto changed = machine->commit();
  REQUIRE(changed.has_value());
  CHECK(std::vector<std::uint32_t>(changed->begin(), changed->end()) ==
        std::vector<std::uint32_t>{1});
}

TEST_CASE("typed setters refuse wrong types, unknown and derived slots",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  REQUIRE(machine->begin().has_value());
  CHECK(
      nacar::is(machine->writeBool(1, true).error(), vm_errors::TYPE_MISMATCH));
  CHECK(nacar::is(machine->writeString(1, "x").error(),
                  vm_errors::TYPE_MISMATCH));
  CHECK(nacar::is(machine->writeLength(9, 1).error(), vm_errors::UNKNOWN_SLOT));
  CHECK(nacar::is(machine->writeLength(2, 1).error(), vm_errors::NOT_A_SOURCE));
  const auto untouched = machine->number(1);
  REQUIRE(untouched.has_value());
  CHECK(*untouched == 0);
  REQUIRE(machine->commit().has_value());
}

TEST_CASE("writes outside a transaction are refused", "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  CHECK(nacar::is(machine->writeLength(1, 5).error(),
                  runtime_errors::NO_TRANSACTION));
  REQUIRE(machine->begin().has_value());
  CHECK(nacar::is(machine->begin().error(), runtime_errors::TRANSACTION_OPEN));
}

TEST_CASE("an alias reads and writes through its group",
          "[runtime-vm][machine]")
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {LENGTH, LENGTH};
  program.groups = {0, 0};
  auto machine = loadOrFail(program);
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeLength(1, 9).has_value());
  REQUIRE(machine->commit().has_value());
  const auto first = machine->number(0);
  const auto second = machine->number(1);
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK(*first == 9);
  CHECK(*second == 9);
}

TEST_CASE("string bindings concatenate and report text",
          "[runtime-vm][machine]")
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {STRING, STRING};
  program.groups = {0, 1};
  program.constants = {text("!")};
  program.code = {op(Opcode::load, STRING, 0),
                  op(Opcode::pushConstant, STRING, 0),
                  op(Opcode::concatenate, STRING)};
  program.bindings = {BindingSpec{.target = 1,
                                  .codeBegin = 0,
                                  .codeCount = 3,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 1}};
  program.dependencies = {0};
  auto machine = loadOrFail(program);
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeString(0, "hi").has_value());
  REQUIRE(machine->commit().has_value());
  const auto value = machine->text(1);
  REQUIRE(value.has_value());
  CHECK(*value == "hi!");
}

TEST_CASE("conditional bindings take the branch chosen at evaluation",
          "[runtime-vm][machine]")
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {BOOLEAN, LENGTH, LENGTH};
  program.groups = {0, 1, 2};
  program.constants = {number(LENGTH, 0)};
  program.code = {op(Opcode::load, BOOLEAN, 0),
                  op(Opcode::jumpIfFalse, BOOLEAN, 4 * 8),
                  op(Opcode::load, LENGTH, 1), op(Opcode::jump, LENGTH, 5 * 8),
                  op(Opcode::pushConstant, LENGTH, 0)};
  program.bindings = {BindingSpec{.target = 2,
                                  .codeBegin = 0,
                                  .codeCount = 5,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 2}};
  program.dependencies = {0, 1};
  auto machine = loadOrFail(program);

  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeBool(0, true).has_value());
  REQUIRE(machine->writeLength(1, 7).has_value());
  REQUIRE(machine->commit().has_value());
  CHECK(*machine->number(2) == 7);

  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeBool(0, false).has_value());
  REQUIRE(machine->commit().has_value());
  CHECK(*machine->number(2) == 0);
}

TEST_CASE("a blob that fails verification does not load",
          "[runtime-vm][machine]")
{
  auto program = oneBinding(LENGTH, {number(LENGTH, 1)},
                            {op(Opcode::pushConstant, LENGTH, 3)});
  const auto bytes = encodeBlob(program);
  REQUIRE(bytes.has_value());
  const auto loaded = loadBlob(*bytes);
  REQUIRE_FALSE(loaded.has_value());
  CHECK(nacar::is(loaded.error(), vm_errors::BAD_INDEX));

  auto corrupt = *bytes;
  corrupt[0] = 'X';
  CHECK(nacar::is(loadBlob(corrupt).error(), vm_errors::BAD_MAGIC));
}

TEST_CASE("the machine reports its cells and live bytes",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  CHECK(machine->slotCount() == 3);
  CHECK(machine->cellCount() == 3);
  CHECK(machine->liveBytes() > 0);
}

TEST_CASE("typed getters refuse unknown slots and the wrong type",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(sumProgram());
  CHECK(nacar::is(machine->number(9).error(), vm_errors::UNKNOWN_SLOT));
  CHECK(nacar::is(machine->text(9).error(), vm_errors::UNKNOWN_SLOT));
  CHECK(nacar::is(machine->text(1).error(), vm_errors::TYPE_MISMATCH));

  auto strings = Program{};

  strings.elements = {Element{}};
  strings.slotTypes = {ValueType::string};
  strings.groups = {0};
  auto words = loadOrFail(strings);
  CHECK(nacar::is(words->number(0).error(), vm_errors::TYPE_MISMATCH));
  REQUIRE(words->text(0).has_value());
  CHECK(words->text(0)->empty());
  CHECK(nacar::is(words->writeString(0, "x").error(),
                  runtime_errors::NO_TRANSACTION));
  CHECK(nacar::is(words->commit().error(), runtime_errors::NO_TRANSACTION));
}

namespace
{
Program colorProgram()
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {COLOR, COLOR, BOOLEAN};
  program.groups = {0, 1, 2};
  program.code = {op(Opcode::load, COLOR, 0), op(Opcode::load, COLOR, 1),
                  op(Opcode::equal, COLOR)};
  program.bindings = {BindingSpec{.target = 2,
                                  .codeBegin = 0,
                                  .codeCount = 3,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 2}};
  program.dependencies = {0, 1};
  return program;
}
}

TEST_CASE("colour slots hold colours and refuse other types",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(colorProgram());
  REQUIRE(machine->begin().has_value());
  CHECK(
      nacar::is(machine->writeLength(0, 1).error(), vm_errors::TYPE_MISMATCH));
  CHECK(
      nacar::is(machine->writeBool(0, true).error(), vm_errors::TYPE_MISMATCH));
  CHECK(nacar::is(machine->writeString(0, "x").error(),
                  vm_errors::TYPE_MISMATCH));
  CHECK(nacar::is(machine->number(0).error(), vm_errors::TYPE_MISMATCH));
  CHECK(nacar::is(machine->color(2).error(), vm_errors::TYPE_MISMATCH));
  REQUIRE(machine->writeColor(0, 0xF5F5F7FF).has_value());
  REQUIRE(machine->writeColor(1, 0x1D1D1FFF).has_value());
  REQUIRE(machine->commit().has_value());
  const auto first = machine->color(0);
  REQUIRE(first.has_value());
  CHECK(*first == 0xF5F5F7FF);
}

TEST_CASE("colour equality compares the packed values after a commit",
          "[runtime-vm][interpreter]")
{
  auto machine = loadOrFail(colorProgram());
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeColor(0, 0x1D1D1FFF).has_value());
  REQUIRE(machine->writeColor(1, 0x1D1D1FFF).has_value());
  REQUIRE(machine->commit().has_value());
  const auto same = machine->number(2);
  REQUIRE(same.has_value());
  CHECK(*same == 1);
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeColor(1, 0x1D1D1FFE).has_value());
  REQUIRE(machine->commit().has_value());
  const auto differ = machine->number(2);
  REQUIRE(differ.has_value());
  CHECK(*differ == 0);
}

namespace
{
Program textProgram()
{
  auto program = Program{};
  program.slotTypes = {LENGTH, LENGTH, LENGTH, LENGTH, LENGTH, LENGTH, LENGTH,
                       LENGTH, LENGTH, LENGTH, LENGTH, COLOR,  LENGTH, LENGTH,
                       LENGTH, LENGTH, LENGTH, STRING, COLOR,  LENGTH};
  program.groups = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,
                    10, 11, 12, 13, 14, 15, 16, 17, 18, 19};
  program.elements =
      {Element{},
       Element{.catalogIndex = std::uint32_t{1}, .parent = 0, .firstSlot = 5},
       Element{.catalogIndex = std::uint32_t{3}, .parent = 0, .firstSlot = 12}};
  return program;
}
}

TEST_CASE("catalog defaults fill the source slots when the blob loads",
          "[runtime-vm][machine]")
{
  auto machine = loadOrFail(textProgram());
  const auto color = machine->color(18);
  REQUIRE(color.has_value());
  CHECK(*color == 0x000000FF);
  const auto rectColor = machine->color(11);
  REQUIRE(rectColor.has_value());
  CHECK(*rectColor == 0);
  const auto fontSize = machine->number(19);
  REQUIRE(fontSize.has_value());
  CHECK(*fontSize == 14000000);
  const auto text = machine->text(17);
  REQUIRE(text.has_value());
  CHECK(*text == "");
}

TEST_CASE("a host write replaces a catalog default", "[runtime-vm][machine]")
{
  auto machine = loadOrFail(textProgram());
  REQUIRE(machine->begin().has_value());
  REQUIRE(machine->writeColor(18, 0x1D1D1FFF).has_value());
  REQUIRE(machine->commit().has_value());
  const auto color = machine->color(18);
  REQUIRE(color.has_value());
  CHECK(*color == 0x1D1D1FFF);
}

TEST_CASE("a shared colour group starts with the default of its representative",
          "[runtime-vm][machine]")
{
  SECTION("the Rect default when Rect is the representative")
  {
    auto program = textProgram();
    program.groups[18] = 11;
    auto machine = loadOrFail(program);
    const auto color = machine->color(18);
    REQUIRE(color.has_value());
    CHECK(*color == 0);
  }
  SECTION("the Text default when Text is the representative")
  {
    auto program = textProgram();
    program.groups[11] = 18;
    auto machine = loadOrFail(program);
    const auto color = machine->color(11);
    REQUIRE(color.has_value());
    CHECK(*color == 0x000000FF);
  }
}
