#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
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
using nacar::vm::MAX_BLOB_BYTES;
using nacar::vm::MAX_CODE_INSTRUCTIONS;
using nacar::vm::MAX_CONSTANTS;
using nacar::vm::MAX_DEPENDENCIES;
using nacar::vm::MAX_ELEMENTS;
using nacar::vm::MAX_SLOTS;
using nacar::vm::MAX_STRING_BYTES;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;
namespace vm_errors = nacar::vm_errors;

Program sample()
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {ValueType::length, ValueType::string,
                       ValueType::boolean};
  program.groups = {0, 1, 2};
  program.constants =
      {Constant{.type = ValueType::length, .number = 42, .text = {}},
       Constant{.type = ValueType::string, .number = 0, .text = "hi"},
       Constant{.type = ValueType::boolean, .number = 1, .text = {}}};
  program.code = {Instruction{.opcode = Opcode::pushConstant,
                              .type = ValueType::length,
                              .operand = 0},
                  Instruction{.opcode = Opcode::negate,
                              .type = ValueType::length,
                              .operand = 0},
                  Instruction{.opcode = Opcode::pushConstant,
                              .type = ValueType::string,
                              .operand = 1},
                  Instruction{.opcode = Opcode::pushConstant,
                              .type = ValueType::boolean,
                              .operand = 2}};
  program.bindings = {BindingSpec{.target = 0,
                                  .codeBegin = 0,
                                  .codeCount = 2,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 1},
                      BindingSpec{.target = 2,
                                  .codeBegin = 2,
                                  .codeCount = 2,
                                  .dependencyBegin = 1,
                                  .dependencyCount = 0}};
  program.dependencies = {2, 1};
  return program;
}

std::vector<std::uint8_t> blobOf(const Program& program)
{
  const auto bytes = encodeBlob(program);
  REQUIRE(bytes.has_value());
  return *bytes;
}

void putU32(std::vector<std::uint8_t>& bytes, std::size_t at,
            std::uint32_t value)
{
  for (auto index = std::size_t{0}; index < 4; ++index) {
    bytes[at + index] = static_cast<std::uint8_t>(value >> (8U * index));
  }
}

Program withSlots(std::size_t count)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes.assign(count, ValueType::length);
  program.groups.resize(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    program.groups[index] = static_cast<std::uint32_t>(index);
  }
  return program;
}

Program withConstants(std::size_t count)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.constants.assign(count, Constant{.type = ValueType::length,
                                           .number = 1,
                                           .text = {}});
  return program;
}

Program withInstructions(std::size_t count)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.code.assign(count, Instruction{.opcode = Opcode::negate,
                                         .type = ValueType::length,
                                         .operand = 0});
  return program;
}

Program withBindings(std::size_t count)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.bindings.assign(count, BindingSpec{});
  return program;
}

Program withDependencies(std::size_t count)
{
  auto program = Program{};
  program.elements = {Element{}};
  program.dependencies.assign(count, 0);
  return program;
}
}

TEST_CASE("blob round trips a program byte for byte", "[runtime-vm][blob]")
{
  const auto bytes = blobOf(sample());
  const auto decoded = decodeBlob(bytes);
  REQUIRE(decoded.has_value());
  CHECK(decoded->constants[1].text == "hi");
  CHECK(decoded->code.size() == 4);
  CHECK(decoded->bindings[1].target == 2);
  REQUIRE(blobOf(*decoded) == bytes);
}

TEST_CASE("blob header carries magic, version and section count",
          "[runtime-vm][blob]")
{
  const auto bytes = blobOf(sample());
  REQUIRE(bytes.size() > 16);
  CHECK(bytes[0] == 'S');
  CHECK(bytes[1] == '3');
  CHECK(bytes[2] == 'B');
  CHECK(bytes[3] == 'C');
  CHECK(bytes[4] == 4);
  CHECK(bytes[5] == 0);
  CHECK(bytes[6] == 7);
  CHECK(bytes[7] == 0);
}

TEST_CASE("decode rejects a short, misnamed, or wrong-version blob",
          "[runtime-vm][blob]")
{
  auto bytes = blobOf(sample());

  const auto shortBlob =
      std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + 10);
  REQUIRE(nacar::is(decodeBlob(shortBlob).error(), vm_errors::TRUNCATED_BLOB));

  auto magic = bytes;
  magic[0] = 'X';
  REQUIRE(nacar::is(decodeBlob(magic).error(), vm_errors::BAD_MAGIC));

  auto version = bytes;
  version[4] = 2;
  REQUIRE(nacar::is(decodeBlob(version).error(), vm_errors::BAD_VERSION));
  version[4] = 3;
  REQUIRE(nacar::is(decodeBlob(version).error(), vm_errors::BAD_VERSION));

  auto trailing = bytes;
  trailing.push_back(0);
  REQUIRE(
      nacar::is(decodeBlob(trailing).error(), vm_errors::BAD_SECTION_TABLE));
}

TEST_CASE("a truncated section is rejected", "[runtime-vm][blob]")
{
  auto bytes = blobOf(sample());
  bytes.resize(bytes.size() - 4);
  putU32(bytes, 8, static_cast<std::uint32_t>(bytes.size()));
  const auto decoded = decodeBlob(bytes);
  REQUIRE_FALSE(decoded.has_value());
  REQUIRE(nacar::is(decoded.error(), vm_errors::TRUNCATED_SECTION));
}

TEST_CASE("a section that breaks its entry size is rejected",
          "[runtime-vm][blob]")
{
  auto bytes = blobOf(sample());
  putU32(bytes, 16 + 12 + 8, 7);
  REQUIRE(nacar::is(decodeBlob(bytes).error(), vm_errors::BAD_SECTION_SIZE));
}

TEST_CASE("slot count is accepted at MAX_SLOTS and rejected above",
          "[runtime-vm][blob][limits]")
{
  REQUIRE(encodeBlob(withSlots(MAX_SLOTS)).has_value());
  const auto over = encodeBlob(withSlots(MAX_SLOTS + 1));
  REQUIRE(nacar::is(over.error(), vm_errors::TOO_MANY_SLOTS));
}

TEST_CASE("constant count is accepted at MAX_CONSTANTS and rejected above",
          "[runtime-vm][blob][limits]")
{
  REQUIRE(encodeBlob(withConstants(MAX_CONSTANTS)).has_value());
  const auto over = encodeBlob(withConstants(MAX_CONSTANTS + 1));
  REQUIRE(nacar::is(over.error(), vm_errors::TOO_MANY_CONSTANTS));
}

TEST_CASE("string bytes are accepted at MAX_STRING_BYTES and rejected above",
          "[runtime-vm][blob][limits]")
{
  auto atLimit = Program{};
  atLimit.elements = {Element{}};
  atLimit.constants.push_back(
      Constant{.type = ValueType::string,
               .number = 0,
               .text = std::string(MAX_STRING_BYTES, 'a')});
  REQUIRE(encodeBlob(atLimit).has_value());

  auto over = Program{};

  over.elements = {Element{}};
  over.constants.push_back(
      Constant{.type = ValueType::string,
               .number = 0,
               .text = std::string(MAX_STRING_BYTES + 1, 'a')});
  REQUIRE(
      nacar::is(encodeBlob(over).error(), vm_errors::TOO_MANY_STRING_BYTES));
}

TEST_CASE(
    "instruction count is accepted at MAX_CODE_INSTRUCTIONS and rejected above",
    "[runtime-vm][blob][limits]")
{
  REQUIRE(encodeBlob(withInstructions(MAX_CODE_INSTRUCTIONS)).has_value());
  const auto over = encodeBlob(withInstructions(MAX_CODE_INSTRUCTIONS + 1));
  REQUIRE(nacar::is(over.error(), vm_errors::TOO_MANY_INSTRUCTIONS));
}

TEST_CASE("binding count is accepted at MAX_BINDINGS and rejected above",
          "[runtime-vm][blob][limits]")
{
  REQUIRE(encodeBlob(withBindings(MAX_BINDINGS)).has_value());
  const auto over = encodeBlob(withBindings(MAX_BINDINGS + 1));
  REQUIRE(nacar::is(over.error(), vm_errors::TOO_MANY_BINDINGS));
}

TEST_CASE("dependency count is accepted at MAX_DEPENDENCIES and rejected above",
          "[runtime-vm][blob][limits]")
{
  REQUIRE(encodeBlob(withDependencies(MAX_DEPENDENCIES)).has_value());
  const auto over = encodeBlob(withDependencies(MAX_DEPENDENCIES + 1));
  REQUIRE(nacar::is(over.error(), vm_errors::TOO_MANY_DEPENDENCIES));
}

TEST_CASE("blob size is rejected above MAX_BLOB_BYTES",
          "[runtime-vm][blob][limits]")
{
  const auto over = std::vector<std::uint8_t>(MAX_BLOB_BYTES + 1, 0);
  REQUIRE(nacar::is(decodeBlob(over).error(), vm_errors::BLOB_TOO_LARGE));

  const auto atLimit = std::vector<std::uint8_t>(MAX_BLOB_BYTES, 0);
  REQUIRE_FALSE(
      nacar::is(decodeBlob(atLimit).error(), vm_errors::BLOB_TOO_LARGE));
}

namespace
{
void appendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
  for (auto index = std::size_t{0}; index < 4; ++index) {
    bytes.push_back(static_cast<std::uint8_t>(value >> (8U * index)));
  }
}

std::vector<std::uint8_t>
assemble(const std::vector<std::vector<std::uint8_t>>& sections)
{
  auto bytes = std::vector<std::uint8_t>{
      'S', '3', 'B', 'C', static_cast<std::uint8_t>(nacar::vm::BLOB_VERSION),
      0,   7,   0,   0,   0,
      0,   0,   0,   0,   0,
      0};
  auto offset = static_cast<std::uint32_t>(
      nacar::vm::BLOB_HEADER_BYTES +
      nacar::vm::BLOB_SECTION_COUNT * nacar::vm::BLOB_SECTION_ENTRY_BYTES);
  for (auto index = std::size_t{0}; index < sections.size(); ++index) {
    const auto size = static_cast<std::uint32_t>(sections[index].size());
    appendU32(bytes, static_cast<std::uint32_t>(index + 1));
    appendU32(bytes, offset);
    appendU32(bytes, size);
    offset += size;
  }
  for (const auto& section : sections) {
    bytes.insert(bytes.end(), section.begin(), section.end());
  }
  putU32(bytes, 8, static_cast<std::uint32_t>(bytes.size()));
  return bytes;
}

std::size_t offsetOfSection(const std::vector<std::uint8_t>& bytes,
                            std::size_t kind)
{
  const auto at = std::size_t{16} + 12 * (kind - 1) + 4;
  return std::size_t{bytes[at]} | std::size_t{bytes[at + 1]} << 8U |
         std::size_t{bytes[at + 2]} << 16U | std::size_t{bytes[at + 3]} << 24U;
}
}

TEST_CASE("decode rejects section counts above each limit",
          "[runtime-vm][blob]")
{
  auto sections =
      std::vector<std::vector<std::uint8_t>>(nacar::vm::BLOB_SECTION_COUNT);
  sections[0].assign(8 * (std::size_t{MAX_SLOTS} + 1), 0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_SLOTS));
  sections[0].clear();
  sections[1].assign(16 * (std::size_t{MAX_CONSTANTS} + 1), 0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_CONSTANTS));
  sections[1].clear();
  sections[2].assign(std::size_t{MAX_STRING_BYTES} + 1, 0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_STRING_BYTES));
  sections[2].clear();
  sections[3].assign(8 * (std::size_t{MAX_CODE_INSTRUCTIONS} + 1), 0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_INSTRUCTIONS));
  sections[3].clear();
  sections[4].assign(20 * (std::size_t{MAX_BINDINGS} + 1), 0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_BINDINGS));
  sections[4].clear();
  sections[5].assign(4 * (std::size_t{MAX_DEPENDENCIES} + 1), 0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_DEPENDENCIES));
  sections[5].clear();
  sections[6].assign(nacar::vm::BLOB_ELEMENT_BYTES *
                         (std::size_t{MAX_ELEMENTS} + 1),
                     0);
  REQUIRE(nacar::is(decodeBlob(assemble(sections)).error(),
                    vm_errors::TOO_MANY_ELEMENTS));
}

TEST_CASE("blob bytes that break one section or field are rejected",
          "[runtime-vm][blob]")
{
  const auto bytes = blobOf(sample());

  auto kind = bytes;
  putU32(kind, 16 + 2 * 12, 9);
  REQUIRE(nacar::is(decodeBlob(kind).error(), vm_errors::BAD_SECTION_TABLE));

  auto count = bytes;
  count[6] = 8;
  REQUIRE(nacar::is(decodeBlob(count).error(), vm_errors::BAD_SECTION_TABLE));

  auto total = bytes;
  putU32(total, 8, static_cast<std::uint32_t>(bytes.size() + 1));
  REQUIRE(nacar::is(decodeBlob(total).error(), vm_errors::TRUNCATED_BLOB));

  auto slot = bytes;
  slot[offsetOfSection(slot, 1)] = 9;
  REQUIRE(nacar::is(decodeBlob(slot).error(), vm_errors::BAD_TYPE_TAG));

  auto constantTag = bytes;
  constantTag[offsetOfSection(constantTag, 2)] = 9;
  REQUIRE(nacar::is(decodeBlob(constantTag).error(), vm_errors::BAD_CONSTANT));

  auto constantLength = bytes;
  putU32(constantLength, offsetOfSection(constantLength, 2) + 4, 1);
  REQUIRE(
      nacar::is(decodeBlob(constantLength).error(), vm_errors::BAD_CONSTANT));

  auto booleanPayload = bytes;
  booleanPayload[offsetOfSection(booleanPayload, 2) + std::size_t{32} + 8] = 2;
  REQUIRE(
      nacar::is(decodeBlob(booleanPayload).error(), vm_errors::BAD_CONSTANT));

  auto textPayload = bytes;
  textPayload[offsetOfSection(textPayload, 2) + 16 + 8] = 0xFF;
  REQUIRE(nacar::is(decodeBlob(textPayload).error(), vm_errors::BAD_CONSTANT));

  auto opcode = bytes;
  opcode[offsetOfSection(opcode, 4)] = 0;
  REQUIRE(nacar::is(decodeBlob(opcode).error(), vm_errors::BAD_OPCODE));

  auto operandType = bytes;
  operandType[offsetOfSection(operandType, 4) + 1] = 9;
  REQUIRE(nacar::is(decodeBlob(operandType).error(), vm_errors::BAD_TYPE_TAG));
}

TEST_CASE("every opcode and value type has a readable name",
          "[runtime-vm][program]")
{
  for (auto tag = std::uint8_t{1}; tag <= 19; ++tag) {
    CHECK(nacar::vm::mnemonicOf(static_cast<Opcode>(tag)) != "?");
  }
  CHECK(nacar::vm::mnemonicOf(static_cast<Opcode>(0)) == "?");
  CHECK(nacar::vm::nameOf(ValueType::boolean) == "bool");
  CHECK(nacar::vm::nameOf(ValueType::string) == "string");
  CHECK(nacar::vm::nameOf(ValueType::length) == "length");
  CHECK(nacar::vm::nameOf(ValueType::duration) == "duration");
  CHECK(nacar::vm::nameOf(ValueType::color) == "color");
  CHECK(nacar::vm::nameOf(static_cast<ValueType>(0)) == "?");
}

TEST_CASE(
    "encoding refuses a program whose group table does not cover every slot",
    "[runtime-vm][blob]")
{
  auto program = sample();
  program.groups.pop_back();
  CHECK(nacar::is(encodeBlob(program).error(), vm_errors::BAD_INDEX));
}

TEST_CASE("the largest program the count limits allow stays below the blob "
          "byte limit",
          "[runtime-vm][blob]")
{
  const auto largest =
      nacar::vm::BLOB_HEADER_BYTES +
      nacar::vm::BLOB_SECTION_COUNT * nacar::vm::BLOB_SECTION_ENTRY_BYTES +
      MAX_SLOTS * nacar::vm::BLOB_SLOT_BYTES +
      MAX_CONSTANTS * nacar::vm::BLOB_CONSTANT_BYTES +
      MAX_CODE_INSTRUCTIONS * nacar::vm::BLOB_INSTRUCTION_BYTES +
      MAX_BINDINGS * nacar::vm::BLOB_BINDING_BYTES +
      MAX_DEPENDENCIES * nacar::vm::BLOB_DEPENDENCY_BYTES +
      MAX_ELEMENTS * nacar::vm::BLOB_ELEMENT_BYTES + MAX_STRING_BYTES;
  CHECK(largest < MAX_BLOB_BYTES);
}

TEST_CASE("a colour constant round trips through the blob",
          "[runtime-vm][blob]")
{
  auto program = Program{};
  program.elements = {Element{}};
  program.slotTypes = {ValueType::color};
  program.groups = {0};
  program.constants = {
      Constant{.type = ValueType::color, .number = 0x1D1D1FFF, .text = {}}};
  program.code = {Instruction{.opcode = Opcode::pushConstant,
                              .type = ValueType::color,
                              .operand = 0}};
  program.bindings = {BindingSpec{.target = 0,
                                  .codeBegin = 0,
                                  .codeCount = 1,
                                  .dependencyBegin = 0,
                                  .dependencyCount = 0}};
  const auto bytes = blobOf(program);
  const auto decoded = decodeBlob(bytes);
  REQUIRE(decoded.has_value());
  CHECK(decoded->constants[0].type == ValueType::color);
  CHECK(decoded->constants[0].number == 0x1D1D1FFF);
  REQUIRE(blobOf(*decoded) == bytes);
}

TEST_CASE("the element table round trips through the blob",
          "[runtime-vm][blob]")
{
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0,
                              .explicitMask = 0x1F},
                      Element{.catalogIndex = std::uint32_t{0},
                              .parent = 0,
                              .firstSlot = 1,
                              .explicitMask = 0x0A},
                      Element{.catalogIndex = std::uint32_t{2},
                              .parent = 0,
                              .firstSlot = 2,
                              .explicitMask = 0x40}};
  const auto bytes = blobOf(program);
  const auto decoded = decodeBlob(bytes);
  REQUIRE(decoded.has_value());
  CHECK(decoded->elements == program.elements);
  REQUIRE(blobOf(*decoded) == bytes);
}

TEST_CASE("an element with an unknown kind or reserved bytes is rejected",
          "[runtime-vm][blob]")
{
  auto program = sample();
  program.elements = {Element{}};
  const auto bytes = blobOf(program);
  const auto offset = offsetOfSection(bytes, 7);

  auto kind = bytes;
  kind[offset] = 9;
  REQUIRE(nacar::is(decodeBlob(kind).error(), vm_errors::BAD_ELEMENT_KIND));

  auto reserved = bytes;
  reserved[offset + 2] = 1;
  REQUIRE(nacar::is(decodeBlob(reserved).error(), vm_errors::BAD_ELEMENT_KIND));

  auto unknown = program;
  unknown.elements[0].catalogIndex = std::uint32_t{9};
  REQUIRE(nacar::is(encodeBlob(unknown).error(), vm_errors::BAD_ELEMENT_KIND));
}

TEST_CASE("blob version 4 stores each element in 16 bytes with its mask",
          "[runtime-vm][blob]")
{
  CHECK(nacar::vm::BLOB_VERSION == 4);
  CHECK(nacar::vm::BLOB_ELEMENT_BYTES == 16);
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0,
                              .explicitMask = 0x1F}};
  const auto bytes = blobOf(program);
  const auto offset = offsetOfSection(bytes, 7);
  CHECK(bytes.size() - offset == 16);
  CHECK(bytes[offset + 12] == 0x1F);
  CHECK(bytes[offset + 13] == 0);
  CHECK(bytes[offset + 14] == 0);
  CHECK(bytes[offset + 15] == 0);
}

TEST_CASE("a version 2 blob with 12-byte elements is rejected",
          "[runtime-vm][blob]")
{
  auto bytes = blobOf(sample());
  bytes[4] = 2;
  REQUIRE(nacar::is(decodeBlob(bytes).error(), vm_errors::BAD_VERSION));
}

TEST_CASE("the explicit mask of each element is read back from its entry",
          "[runtime-vm][blob]")
{
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0,
                              .explicitMask = 0}};
  auto bytes = blobOf(program);
  const auto offset = offsetOfSection(bytes, 7);
  putU32(bytes, offset + 12, 0x12);
  const auto decoded = decodeBlob(bytes);
  REQUIRE(decoded.has_value());
  CHECK(decoded->elements[0].explicitMask == 0x12);
}

TEST_CASE("a catalog element's mask may name only its own properties",
          "[runtime-vm][blob]")
{
  const auto catalogCount =
      nacar::catalog::catalogElements()[1].properties.size();
  CHECK(catalogCount == 7);
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0},
                      Element{.catalogIndex = std::uint32_t{1},
                              .parent = 0,
                              .firstSlot = 1,
                              .explicitMask = 0x7F}};
  REQUIRE(blobOf(program).size() > 0);
  program.elements[1].explicitMask = 0x80;
  REQUIRE(nacar::is(encodeBlob(program).error(), vm_errors::BAD_ELEMENT_MASK));

  program.elements[1].explicitMask = 0;
  auto bytes = blobOf(program);
  const auto offset = offsetOfSection(bytes, 7) + 16;
  putU32(bytes, offset + 12, 0x80);
  REQUIRE(nacar::is(decodeBlob(bytes).error(), vm_errors::BAD_ELEMENT_MASK));
}

TEST_CASE("a component's mask may name only its five Item properties",
          "[runtime-vm][blob]")
{
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0,
                              .explicitMask = 0x1F}};
  CHECK(encodeBlob(program).has_value());
  program.elements[0].explicitMask = 0x20;
  REQUIRE(nacar::is(encodeBlob(program).error(), vm_errors::BAD_ELEMENT_MASK));
  auto bytes = blobOf(sample());
  putU32(bytes, offsetOfSection(bytes, 7) + 12, 0x20);
  REQUIRE(nacar::is(decodeBlob(bytes).error(), vm_errors::BAD_ELEMENT_MASK));
}

TEST_CASE("an element's role is stored in byte 1 of its entry and round trips",
          "[runtime-vm][blob]")
{
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0,
                              .role = nacar::vm::ElementRole::state}};
  const auto bytes = blobOf(program);
  const auto offset = offsetOfSection(bytes, 7);
  CHECK(bytes[offset + 1] == 1);
  const auto decoded = decodeBlob(bytes);
  REQUIRE(decoded.has_value());
  CHECK(decoded->elements[0].role == nacar::vm::ElementRole::state);
  REQUIRE(blobOf(*decoded) == bytes);
}

TEST_CASE("a role byte other than visual or state is rejected",
          "[runtime-vm][blob]")
{
  auto program = sample();
  program.elements = {Element{.catalogIndex = std::nullopt,
                              .parent = nacar::vm::NO_PARENT,
                              .firstSlot = 0}};
  auto bytes = blobOf(program);
  bytes[offsetOfSection(bytes, 7) + 1] = 2;
  REQUIRE(nacar::is(decodeBlob(bytes).error(), vm_errors::BAD_ELEMENT_ROLE));
}
