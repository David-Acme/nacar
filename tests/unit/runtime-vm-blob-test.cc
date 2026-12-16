#include "runtime/vm/blob.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace
{
using nacar::Result;
using nacar::vm::BindingSpec;
using nacar::vm::Constant;
using nacar::vm::decodeBlob;
using nacar::vm::encodeBlob;
using nacar::vm::Instruction;
using nacar::vm::MAX_BINDINGS;
using nacar::vm::MAX_BLOB_BYTES;
using nacar::vm::MAX_CODE_INSTRUCTIONS;
using nacar::vm::MAX_CONSTANTS;
using nacar::vm::MAX_DEPENDENCIES;
using nacar::vm::MAX_SLOTS;
using nacar::vm::MAX_STRING_BYTES;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;
namespace vm_errors = nacar::vm_errors;

Program sample()
{
  auto program = Program{};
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
  program.constants.assign(count, Constant{.type = ValueType::length,
                                           .number = 1,
                                           .text = {}});
  return program;
}

Program withInstructions(std::size_t count)
{
  auto program = Program{};
  program.code.assign(count, Instruction{.opcode = Opcode::negate,
                                         .type = ValueType::length,
                                         .operand = 0});
  return program;
}

Program withBindings(std::size_t count)
{
  auto program = Program{};
  program.bindings.assign(count, BindingSpec{});
  return program;
}

Program withDependencies(std::size_t count)
{
  auto program = Program{};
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
  CHECK(bytes[0] == 'N');
  CHECK(bytes[1] == 'A');
  CHECK(bytes[2] == 'C');
  CHECK(bytes[3] == 'B');
  CHECK(bytes[4] == 1);
  CHECK(bytes[5] == 0);
  CHECK(bytes[6] == 6);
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
  atLimit.constants.push_back(
      Constant{.type = ValueType::string,
               .number = 0,
               .text = std::string(MAX_STRING_BYTES, 'a')});
  REQUIRE(encodeBlob(atLimit).has_value());

  auto over = Program{};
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
