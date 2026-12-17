#include "runtime/reactive/cell.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/verifier.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <utility>
#include <vector>

namespace
{
using nacar::Result;
using nacar::vm::BindingSpec;
using nacar::vm::Constant;
using nacar::vm::decodeBlob;
using nacar::vm::Element;
using nacar::vm::encodeBlob;
using nacar::vm::Instruction;
using nacar::vm::MAX_BINDINGS;
using nacar::vm::MAX_CODE_INSTRUCTIONS;
using nacar::vm::MAX_CONSTANTS;
using nacar::vm::MAX_DEPENDENCIES;
using nacar::vm::MAX_SLOTS;
using nacar::vm::MAX_STACK_DEPTH;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;
using nacar::vm::VerifiedGraph;
using nacar::vm::verifyProgram;
namespace vm_errors = nacar::vm_errors;
namespace reactive = nacar::reactive;

constexpr auto LENGTH = ValueType::length;
constexpr auto BOOLEAN = ValueType::boolean;
constexpr auto COLOR = ValueType::color;
constexpr auto STRING = ValueType::string;

Instruction op(Opcode opcode, ValueType type, std::uint32_t operand = 0)
{
  return Instruction{.opcode = opcode, .type = type, .operand = operand};
}

Opcode opcodeFromTag(std::uint8_t tag)
{
  return std::bit_cast<Opcode>(tag);
}

Program valid()
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {LENGTH, LENGTH, LENGTH};
  program.groups = {0, 1, 2};
  program.constants = {Constant{.type = LENGTH, .number = 5, .text = {}}};
  program.code = {op(Opcode::load, LENGTH, 0), op(Opcode::load, LENGTH, 1),
                  op(Opcode::add, LENGTH)};
  program.bindings = {BindingSpec{.target = 2,
                                  .codeBegin = 0,
                                  .codeCount = 3,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 2}};
  program.dependencies = {0, 1};
  return program;
}

Program conditional()
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {BOOLEAN, LENGTH, LENGTH};
  program.groups = {0, 1, 2};
  program.constants = {Constant{.type = LENGTH, .number = 0, .text = {}}};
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
  return program;
}

Result<VerifiedGraph> verifyThroughBlob(const Program& program)
{
  const auto bytes = encodeBlob(program);
  REQUIRE(bytes.has_value());
  const auto decoded = decodeBlob(*bytes);
  REQUIRE(decoded.has_value());
  return verifyProgram(*decoded);
}

void requireRejected(const Result<VerifiedGraph>& verified,
                     const nacar::ErrorDefinition& definition)
{
  REQUIRE(!verified.has_value());
  REQUIRE(nacar::is(verified.error(), definition));
}

std::uint32_t readU32(const std::vector<std::uint8_t>& bytes, std::size_t at)
{
  auto value = std::uint32_t{0};
  for (auto index = std::size_t{0}; index < 4; ++index) {
    value |= std::uint32_t{bytes[at + index]} << (8U * index);
  }
  return value;
}

void putU32(std::vector<std::uint8_t>& bytes, std::size_t at,
            std::uint32_t value)
{
  for (auto index = std::size_t{0}; index < 4; ++index) {
    bytes[at + index] = static_cast<std::uint8_t>(value >> (8U * index));
  }
}

Program sourcesOnly(std::size_t count)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes.assign(count, LENGTH);
  program.groups.resize(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    program.groups[index] = static_cast<std::uint32_t>(index);
  }
  return program;
}
}

TEST_CASE("a valid program verifies and maps every slot to a cell",
          "[runtime-vm][verifier]")
{
  const auto verified = verifyProgram(valid());
  REQUIRE(verified.has_value());
  REQUIRE(verified->cellOfSlot.size() == 3);
  CHECK(verified->graph.kind(verified->cellOfSlot[0]) ==
        reactive::CellKind::source);
  CHECK(verified->graph.kind(verified->cellOfSlot[1]) ==
        reactive::CellKind::source);
  CHECK(verified->graph.kind(verified->cellOfSlot[2]) ==
        reactive::CellKind::derived);
}

TEST_CASE("a conditional jump program verifies", "[runtime-vm][verifier]")
{
  REQUIRE(verifyProgram(conditional()).has_value());
}

TEST_CASE("a flipped index byte in a blob is rejected",
          "[runtime-vm][verifier][corruption]")
{
  const auto bytes = encodeBlob(valid());
  REQUIRE(bytes.has_value());
  auto corrupt = *bytes;
  const auto codeAt = readU32(corrupt, 16 + 3 * 12 + 4);
  putU32(corrupt, codeAt + 4, 9);
  const auto decoded = decodeBlob(corrupt);
  REQUIRE(decoded.has_value());
  requireRejected(verifyProgram(*decoded), vm_errors::BAD_INDEX);
}

TEST_CASE("a misaligned jump is rejected", "[runtime-vm][verifier][corruption]")
{
  auto program = conditional();
  program.code[1].operand = 4 * 8 + 3;
  requireRejected(verifyThroughBlob(program), vm_errors::BAD_JUMP);
}

TEST_CASE("a backward jump is rejected", "[runtime-vm][verifier][corruption]")
{
  auto program = conditional();
  program.code[3].operand = 0;
  requireRejected(verifyThroughBlob(program), vm_errors::BAD_JUMP);
}

TEST_CASE("a jump past the end of its binding is rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = conditional();
  program.code[3].operand = 6 * 8;
  requireRejected(verifyThroughBlob(program), vm_errors::BAD_JUMP);
}

TEST_CASE("an instruction no path reaches is rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = valid();
  program.code = {op(Opcode::pushConstant, LENGTH, 0),
                  op(Opcode::jump, LENGTH, 3 * 8), op(Opcode::negate, LENGTH)};
  program.bindings[0].codeCount = 3;
  requireRejected(verifyThroughBlob(program), vm_errors::BAD_JUMP);
}

TEST_CASE("stack underflow is rejected", "[runtime-vm][verifier][corruption]")
{
  auto program = valid();
  program.code = {op(Opcode::load, LENGTH, 0), op(Opcode::add, LENGTH)};
  program.bindings[0].codeCount = 2;
  program.dependencies = {0};
  program.bindings[0].dependencyCount = 1;
  requireRejected(verifyThroughBlob(program), vm_errors::STACK_UNDERFLOW);
}

TEST_CASE("stack depth is accepted at MAX_STACK_DEPTH and rejected one above",
          "[runtime-vm][verifier][limits]")
{
  auto atLimit = valid();
  atLimit.code.clear();
  for (auto index = std::uint32_t{0}; index < MAX_STACK_DEPTH; ++index) {
    atLimit.code.push_back(op(Opcode::pushConstant, LENGTH, 0));
  }
  for (auto index = std::uint32_t{1}; index < MAX_STACK_DEPTH; ++index) {
    atLimit.code.push_back(op(Opcode::add, LENGTH));
  }
  atLimit.bindings[0].codeCount =
      static_cast<std::uint32_t>(atLimit.code.size());
  atLimit.dependencies.clear();
  atLimit.bindings[0].dependencyCount = 0;
  REQUIRE(verifyThroughBlob(atLimit).has_value());

  auto over = atLimit;
  over.code.clear();
  for (auto index = std::uint32_t{0}; index <= MAX_STACK_DEPTH; ++index) {
    over.code.push_back(op(Opcode::pushConstant, LENGTH, 0));
  }
  over.bindings[0].codeCount = static_cast<std::uint32_t>(over.code.size());
  requireRejected(verifyThroughBlob(over), vm_errors::STACK_OVERFLOW);
}

TEST_CASE("a type mismatch in a load is rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = valid();
  program.code[0] = op(Opcode::load, BOOLEAN, 0);
  requireRejected(verifyThroughBlob(program), vm_errors::TYPE_MISMATCH);
}

TEST_CASE("a unit operation on booleans is rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = valid();
  program.slotTypes = {BOOLEAN, BOOLEAN, LENGTH};
  program.code = {op(Opcode::load, BOOLEAN, 0), op(Opcode::load, BOOLEAN, 1),
                  op(Opcode::add, BOOLEAN)};
  requireRejected(verifyThroughBlob(program), vm_errors::TYPE_MISMATCH);
}

TEST_CASE("a binding that leaves the wrong type is rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = valid();
  program.slotTypes[2] = BOOLEAN;
  program.code = {op(Opcode::load, LENGTH, 0)};
  program.bindings[0].codeCount = 1;
  program.dependencies = {0};
  program.bindings[0].dependencyCount = 1;
  requireRejected(verifyThroughBlob(program), vm_errors::TYPE_MISMATCH);
}

TEST_CASE("a cycle between two bindings is rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {LENGTH, LENGTH};
  program.groups = {0, 1};
  program.code = {op(Opcode::load, LENGTH, 1), op(Opcode::load, LENGTH, 0)};
  program.bindings = {BindingSpec{.target = 0,
                                  .codeBegin = 0,
                                  .codeCount = 1,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 1},
                      BindingSpec{.target = 1,
                                  .codeBegin = 1,
                                  .codeCount = 1,
                                  .dependencyBegin = 1,
                                  .dependencyCount = 1}};
  program.dependencies = {1, 0};
  requireRejected(verifyThroughBlob(program), vm_errors::BINDING_CYCLE);
}

TEST_CASE("a binding that reads its own slot is rejected as a cycle",
          "[runtime-vm][verifier][corruption]")
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {LENGTH};
  program.groups = {0};
  program.code = {op(Opcode::load, LENGTH, 0)};
  program.bindings = {BindingSpec{.target = 0,
                                  .codeBegin = 0,
                                  .codeCount = 1,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 1}};
  program.dependencies = {0};
  requireRejected(verifyThroughBlob(program), vm_errors::BINDING_CYCLE);
}

TEST_CASE("two bindings on one slot are rejected",
          "[runtime-vm][verifier][corruption]")
{
  auto program = valid();
  program.bindings.push_back(program.bindings[0]);
  requireRejected(verifyThroughBlob(program), vm_errors::DUPLICATE_WRITER);
}

TEST_CASE("slot count is accepted at MAX_SLOTS and rejected above",
          "[runtime-vm][verifier][limits]")
{
  REQUIRE(verifyProgram(sourcesOnly(MAX_SLOTS)).has_value());
  requireRejected(verifyProgram(sourcesOnly(MAX_SLOTS + 1)),
                  vm_errors::TOO_MANY_SLOTS);
}

TEST_CASE("constant count is accepted at MAX_CONSTANTS and rejected above",
          "[runtime-vm][verifier][limits]")
{
  auto atLimit = valid();
  atLimit.constants.assign(MAX_CONSTANTS,
                           Constant{.type = LENGTH, .number = 1, .text = {}});
  REQUIRE(verifyProgram(atLimit).has_value());

  auto over = valid();
  over.constants.assign(MAX_CONSTANTS + 1,
                        Constant{.type = LENGTH, .number = 1, .text = {}});
  requireRejected(verifyProgram(over), vm_errors::TOO_MANY_CONSTANTS);
}

TEST_CASE(
    "instruction count is accepted at MAX_CODE_INSTRUCTIONS and rejected above",
    "[runtime-vm][verifier][limits]")
{
  auto atLimit = valid();
  atLimit.code.assign(MAX_CODE_INSTRUCTIONS, op(Opcode::negate, LENGTH));
  atLimit.code[0] = op(Opcode::pushConstant, LENGTH, 0);
  atLimit.bindings[0].codeCount = MAX_CODE_INSTRUCTIONS;
  atLimit.dependencies.clear();
  atLimit.bindings[0].dependencyCount = 0;
  REQUIRE(verifyProgram(atLimit).has_value());

  auto over = atLimit;
  over.code.push_back(op(Opcode::negate, LENGTH));
  over.bindings[0].codeCount = MAX_CODE_INSTRUCTIONS + 1;
  requireRejected(verifyProgram(over), vm_errors::TOO_MANY_INSTRUCTIONS);
}

TEST_CASE("binding count is accepted at MAX_BINDINGS and rejected above",
          "[runtime-vm][verifier][limits]")
{
  auto atLimit = sourcesOnly(MAX_BINDINGS);
  atLimit.constants = {Constant{.type = LENGTH, .number = 1, .text = {}}};
  atLimit.code = {op(Opcode::pushConstant, LENGTH, 0)};
  for (auto index = std::size_t{0}; index < MAX_BINDINGS; ++index) {
    atLimit.bindings.push_back(
        BindingSpec{.target = static_cast<std::uint32_t>(index),
                    .codeBegin = 0,
                    .codeCount = 1,
                    .dependencyBegin = 0,
                    .dependencyCount = 0});
  }
  REQUIRE(verifyProgram(atLimit).has_value());

  auto over = atLimit;
  over.bindings.push_back(over.bindings.back());
  requireRejected(verifyProgram(over), vm_errors::TOO_MANY_BINDINGS);
}

TEST_CASE("dependency count is accepted at MAX_DEPENDENCIES and rejected above",
          "[runtime-vm][verifier][limits]")
{
  auto atLimit = sourcesOnly(2);
  atLimit.code = {op(Opcode::load, LENGTH, 0)};
  atLimit.bindings = {BindingSpec{.target = 1,
                                  .codeBegin = 0,
                                  .codeCount = 1,
                                  .dependencyBegin = 0,
                                  .dependencyCount = MAX_DEPENDENCIES}};
  atLimit.dependencies.assign(MAX_DEPENDENCIES, 0);
  REQUIRE(verifyProgram(atLimit).has_value());

  auto over = atLimit;
  over.dependencies.push_back(0);
  over.bindings[0].dependencyCount = MAX_DEPENDENCIES + 1;
  requireRejected(verifyProgram(over), vm_errors::TOO_MANY_DEPENDENCIES);
}

namespace
{
struct Probe
{
  Opcode opcode;
  ValueType type;
};

Instruction pushed(ValueType type)
{
  auto index = std::uint32_t{2};
  if (type == LENGTH) {
    index = 0;
  }
  else if (type == BOOLEAN) {
    index = 1;
  }
  return op(Opcode::pushConstant, type, index);
}

Program withCode(std::vector<Instruction> code, ValueType result)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {result};
  program.groups = {0};
  program.constants = {Constant{.type = LENGTH, .number = 5, .text = {}},
                       Constant{.type = BOOLEAN, .number = 1, .text = {}},
                       Constant{.type = ValueType::string,
                                .number = 0,
                                .text = "ab"}};
  program.bindings = {
      BindingSpec{.target = 0,
                  .codeBegin = 0,
                  .codeCount = static_cast<std::uint32_t>(code.size()),
                  .dependencyBegin = 0,
                  .dependencyCount = 0}};
  program.code = std::move(code);
  return program;
}
}

TEST_CASE("an operator without enough operands underflows the stack",
          "[runtime-vm][verifier]")
{
  const auto probes =
      std::vector<Probe>{{.opcode = Opcode::add, .type = LENGTH},
                         {.opcode = Opcode::subtract, .type = LENGTH},
                         {.opcode = Opcode::multiply, .type = LENGTH},
                         {.opcode = Opcode::divide, .type = LENGTH},
                         {.opcode = Opcode::equal, .type = LENGTH},
                         {.opcode = Opcode::notEqual, .type = LENGTH},
                         {.opcode = Opcode::less, .type = LENGTH},
                         {.opcode = Opcode::lessEqual, .type = LENGTH},
                         {.opcode = Opcode::greater, .type = LENGTH},
                         {.opcode = Opcode::greaterEqual, .type = LENGTH},
                         {.opcode = Opcode::logicalAnd, .type = BOOLEAN},
                         {.opcode = Opcode::logicalOr, .type = BOOLEAN},
                         {.opcode = Opcode::concatenate,
                          .type = ValueType::string}};
  for (const auto& probe : probes) {
    requireRejected(verifyProgram(
                        withCode({op(probe.opcode, probe.type)}, LENGTH)),
                    vm_errors::STACK_UNDERFLOW);
    requireRejected(verifyProgram(withCode({pushed(probe.type),
                                            op(probe.opcode, probe.type)},
                                           LENGTH)),
                    vm_errors::STACK_UNDERFLOW);
  }
  requireRejected(verifyProgram(withCode({op(Opcode::negate, LENGTH)}, LENGTH)),
                  vm_errors::STACK_UNDERFLOW);
  requireRejected(verifyProgram(
                      withCode({op(Opcode::logicalNot, BOOLEAN)}, BOOLEAN)),
                  vm_errors::STACK_UNDERFLOW);
  requireRejected(verifyProgram(
                      withCode({op(Opcode::jumpIfFalse, BOOLEAN, 8)}, LENGTH)),
                  vm_errors::STACK_UNDERFLOW);
}

TEST_CASE("operators and constants reject operands of the wrong type",
          "[runtime-vm][verifier]")
{
  requireRejected(verifyProgram(
                      withCode({pushed(BOOLEAN), op(Opcode::negate, BOOLEAN)},
                               BOOLEAN)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(withCode({pushed(BOOLEAN), pushed(BOOLEAN),
                                          op(Opcode::less, BOOLEAN)},
                                         BOOLEAN)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(
                      withCode({pushed(LENGTH), op(Opcode::logicalNot, LENGTH)},
                               BOOLEAN)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(withCode({pushed(LENGTH), pushed(LENGTH),
                                          op(Opcode::logicalAnd, LENGTH)},
                                         BOOLEAN)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(withCode({pushed(LENGTH), pushed(LENGTH),
                                          op(Opcode::concatenate, LENGTH)},
                                         ValueType::string)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(
                      withCode({pushed(LENGTH),
                                op(Opcode::jumpIfFalse, LENGTH, 2 * 8)},
                               LENGTH)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(
                      withCode({op(Opcode::pushConstant, LENGTH, 1)}, LENGTH)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(withCode({pushed(BOOLEAN), pushed(LENGTH),
                                          op(Opcode::add, LENGTH)},
                                         LENGTH)),
                  vm_errors::TYPE_MISMATCH);
}

TEST_CASE("paths that meet at one instruction must agree on depth and type",
          "[runtime-vm][verifier]")
{
  requireRejected(verifyProgram(
                      withCode({pushed(BOOLEAN),
                                op(Opcode::jumpIfFalse, BOOLEAN, 3 * 8),
                                pushed(LENGTH), pushed(LENGTH)},
                               LENGTH)),
                  vm_errors::STACK_RESIDUE);
  requireRejected(verifyProgram(
                      withCode({pushed(BOOLEAN),
                                op(Opcode::jumpIfFalse, BOOLEAN, 4 * 8),
                                pushed(LENGTH), op(Opcode::jump, LENGTH, 5 * 8),
                                pushed(BOOLEAN)},
                               LENGTH)),
                  vm_errors::TYPE_MISMATCH);
  requireRejected(verifyProgram(
                      withCode({pushed(LENGTH), pushed(LENGTH)}, LENGTH)),
                  vm_errors::STACK_RESIDUE);
  requireRejected(verifyProgram(withCode({}, LENGTH)),
                  vm_errors::STACK_RESIDUE);
}

TEST_CASE("program tables are checked before any binding runs",
          "[runtime-vm][verifier]")
{
  auto groups = valid();
  groups.groups.pop_back();
  requireRejected(verifyProgram(groups), vm_errors::BAD_INDEX);

  auto tag = valid();
  tag.slotTypes[0] = static_cast<ValueType>(tag.slotTypes.size() + 6);
  requireRejected(verifyProgram(tag), vm_errors::BAD_TYPE_TAG);

  auto group = valid();
  group.groups[1] = 9;
  requireRejected(verifyProgram(group), vm_errors::BAD_INDEX);

  auto mixed = valid();
  mixed.slotTypes[1] = BOOLEAN;
  mixed.groups[1] = 0;
  requireRejected(verifyProgram(mixed), vm_errors::TYPE_MISMATCH);

  auto constant = valid();
  constant.constants[0].type =
      static_cast<ValueType>(constant.constants.size() + 6);
  requireRejected(verifyProgram(constant), vm_errors::BAD_CONSTANT);

  auto boolean = valid();
  boolean.constants.push_back(
      Constant{.type = BOOLEAN, .number = 2, .text = {}});
  requireRejected(verifyProgram(boolean), vm_errors::BAD_CONSTANT);

  auto dependency = valid();
  dependency.dependencies[0] = 9;
  requireRejected(verifyProgram(dependency), vm_errors::BAD_INDEX);

  auto target = valid();
  target.bindings[0].target = 9;
  requireRejected(verifyProgram(target), vm_errors::BAD_INDEX);

  auto code = valid();
  code.bindings[0].codeCount = 100;
  requireRejected(verifyProgram(code), vm_errors::BAD_INDEX);

  auto dependencies = valid();
  dependencies.bindings[0].dependencyCount = 100;
  requireRejected(verifyProgram(dependencies), vm_errors::BAD_INDEX);
}

TEST_CASE("an opcode outside the instruction table is rejected",
          "[runtime-vm][verifier][corruption]")
{
  requireRejected(verifyProgram(
                      withCode({op(opcodeFromTag(0), LENGTH)}, LENGTH)),
                  vm_errors::BAD_OPCODE);
  requireRejected(verifyProgram(
                      withCode({op(opcodeFromTag(200), LENGTH)}, LENGTH)),
                  vm_errors::BAD_OPCODE);
}

TEST_CASE("an unconditional jump onto a path with another depth is rejected",
          "[runtime-vm][verifier]")
{
  requireRejected(verifyProgram(
                      withCode({pushed(BOOLEAN),
                                op(Opcode::jumpIfFalse, BOOLEAN, 4 * 8),
                                pushed(LENGTH), op(Opcode::jump, LENGTH, 4 * 8),
                                pushed(LENGTH)},
                               LENGTH)),
                  vm_errors::STACK_RESIDUE);
}

TEST_CASE("colour constants must fit in 32 bits", "[runtime-vm][verifier]")
{
  auto widest = valid();
  widest.constants.push_back(
      Constant{.type = COLOR, .number = 0xFFFFFFFF, .text = {}});
  CHECK(verifyProgram(widest).has_value());

  auto overflow = valid();
  overflow.constants.push_back(
      Constant{.type = COLOR, .number = 0x100000000, .text = {}});
  requireRejected(verifyProgram(overflow), vm_errors::BAD_CONSTANT);

  auto negative = valid();
  negative.constants.push_back(
      Constant{.type = COLOR, .number = -1, .text = {}});
  requireRejected(verifyProgram(negative), vm_errors::BAD_CONSTANT);
}

TEST_CASE("colour equality verifies and colour ordering does not",
          "[runtime-vm][verifier]")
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
  CHECK(verifyProgram(program).has_value());

  program.code[2] = op(Opcode::less, COLOR);
  requireRejected(verifyProgram(program), vm_errors::TYPE_MISMATCH);
}

namespace
{
Program elementTree()
{
  auto program = Program{};
  program.slotTypes = {LENGTH, LENGTH, LENGTH, LENGTH, LENGTH, LENGTH,
                       LENGTH, LENGTH, LENGTH, LENGTH, LENGTH, COLOR};
  program.groups = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0},
                      Element{.catalogIndex = std::uint32_t{1},
                              .parent = 0,
                              .firstSlot = 5}};
  return program;
}
}

TEST_CASE("a component with a catalog child in pre-order verifies",
          "[runtime-vm][verifier]")
{
  CHECK(verifyProgram(elementTree()).has_value());
}

TEST_CASE("the element tree must be pre-order with component roots",
          "[runtime-vm][verifier]")
{
  auto child = elementTree();
  child.elements[1].parent = 1;
  requireRejected(verifyProgram(child), vm_errors::BAD_ELEMENT_TREE);

  auto catalogRoot = elementTree();
  catalogRoot.elements[0].catalogIndex = std::uint32_t{1};
  requireRejected(verifyProgram(catalogRoot), vm_errors::BAD_ELEMENT_TREE);

  auto reopened = elementTree();
  reopened.elements.insert(reopened.elements.begin() + 1,
                           Element{.catalogIndex = std::nullopt,
                                   .parent = nacar::vm::NO_PARENT,
                                   .firstSlot = 5});
  requireRejected(verifyProgram(reopened), vm_errors::BAD_ELEMENT_TREE);

  auto empty = elementTree();
  empty.elements.clear();
  requireRejected(verifyProgram(empty), vm_errors::BAD_ELEMENT_TREE);
}

TEST_CASE("an explicit mask names only the properties its element has",
          "[runtime-vm][verifier]")
{
  auto component = elementTree();
  component.elements[0].explicitMask = 0x1F;
  CHECK(verifyProgram(component).has_value());
  component.elements[0].explicitMask = 0x20;
  requireRejected(verifyProgram(component), vm_errors::BAD_ELEMENT_MASK);

  auto rect = elementTree();
  rect.elements[1].explicitMask = 0x7F;
  CHECK(verifyProgram(rect).has_value());
  rect.elements[1].explicitMask = 0x80;
  requireRejected(verifyProgram(rect), vm_errors::BAD_ELEMENT_MASK);
}

TEST_CASE("element slot ranges cover the slots in order and match their kind",
          "[runtime-vm][verifier]")
{
  auto unknown = elementTree();
  unknown.elements[1].catalogIndex = std::uint32_t{9};
  requireRejected(verifyProgram(unknown), vm_errors::BAD_ELEMENT_KIND);

  auto shifted = elementTree();
  shifted.elements[0].firstSlot = 1;
  requireRejected(verifyProgram(shifted), vm_errors::BAD_ELEMENT_SLOTS);

  auto shortened = elementTree();
  shortened.elements.push_back(
      Element{.catalogIndex = std::nullopt, .parent = 0, .firstSlot = 11});
  requireRejected(verifyProgram(shortened), vm_errors::BAD_ELEMENT_SLOTS);

  auto backwards = elementTree();
  backwards.elements.push_back(
      Element{.catalogIndex = std::nullopt, .parent = 0, .firstSlot = 3});
  backwards.elements[1].firstSlot = 5;
  requireRejected(verifyProgram(backwards), vm_errors::BAD_ELEMENT_SLOTS);

  auto typed = elementTree();
  typed.slotTypes[11] = LENGTH;
  requireRejected(verifyProgram(typed), vm_errors::TYPE_MISMATCH);
}

namespace
{
Program textTree()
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

TEST_CASE("catalog defaults that disagree on a shared value are accepted, the "
          "representative's default wins",
          "[runtime-vm][verifier]")
{
  auto shared = textTree();
  shared.groups[18] = 11;
  CHECK(verifyProgram(shared).has_value());
}

TEST_CASE("catalog defaults that agree on a shared value are accepted",
          "[runtime-vm][verifier]")
{
  auto agreeing = textTree();
  agreeing.groups[6] = 5;
  CHECK(verifyProgram(agreeing).has_value());
}

TEST_CASE("a derived group takes its value from its binding, not a default",
          "[runtime-vm][verifier]")
{
  auto derived = textTree();
  derived.groups[18] = 11;
  derived.constants = {Constant{.type = COLOR, .number = 1, .text = {}}};
  derived.code = {op(Opcode::pushConstant, COLOR, 0)};
  derived.bindings = {BindingSpec{.target = 11,
                                  .codeBegin = 0,
                                  .codeCount = 1,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 0}};
  CHECK(verifyProgram(derived).has_value());
}

namespace
{
Program stateRoot()
{
  auto program = elementTree();
  program.slotTypes.resize(5);
  program.groups.resize(5);
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0,
                              .role = nacar::vm::ElementRole::state}};
  return program;
}
}

TEST_CASE("a state element is a component with no mask and no children",
          "[runtime-vm][verifier]")
{
  CHECK(verifyProgram(stateRoot()).has_value());

  auto catalog = stateRoot();
  catalog.elements[0].catalogIndex = std::uint32_t{1};
  requireRejected(verifyProgram(catalog), vm_errors::BAD_ELEMENT_ROLE);

  auto masked = stateRoot();
  masked.elements[0].explicitMask = 0x01;
  requireRejected(verifyProgram(masked), vm_errors::BAD_ELEMENT_MASK);

  auto parent = elementTree();
  parent.elements[0].role = nacar::vm::ElementRole::state;
  requireRejected(verifyProgram(parent), vm_errors::BAD_ELEMENT_ROLE);
}
