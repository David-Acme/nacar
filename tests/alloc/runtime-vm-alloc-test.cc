#include "allocation-counter.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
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

constexpr auto LENGTH = ValueType::length;
constexpr auto SOURCE_COUNT = std::uint32_t{8};
constexpr auto DERIVED_COUNT = std::uint32_t{64};
constexpr auto WARM_UP_FRAMES = std::size_t{10};
constexpr auto FRAMES = std::size_t{1000};

Instruction op(Opcode opcode, std::uint32_t operand = 0)
{
  return Instruction{.opcode = opcode, .type = LENGTH, .operand = operand};
}

Program program()
{
  auto program = Program{};
  program.elements = {Element{}};
  const auto slots = SOURCE_COUNT + DERIVED_COUNT;
  program.slotTypes.assign(slots, LENGTH);
  program.groups.resize(slots);
  for (auto slot = std::uint32_t{0}; slot < slots; ++slot) {
    program.groups[slot] = slot;
  }
  program.constants = {Constant{.type = LENGTH, .number = 1000000, .text = {}}};
  for (auto index = std::uint32_t{0}; index < DERIVED_COUNT; ++index) {
    const auto first = index % SOURCE_COUNT;
    const auto second = (index * 3 + 1) % SOURCE_COUNT;
    program.code.push_back(op(Opcode::load, first));
    program.code.push_back(op(Opcode::load, second));
    program.code.push_back(op(Opcode::add));
    program.code.push_back(op(Opcode::pushConstant, 0));
    program.code.push_back(op(Opcode::add));
    program.dependencies.push_back(first);
    program.dependencies.push_back(second);
    program.bindings.push_back(BindingSpec{.target = SOURCE_COUNT + index,
                                           .codeBegin = index * 5,
                                           .codeCount = 5,
                                           .dependencyBegin = index * 2,
                                           .dependencyCount = 2});
  }
  return program;
}

std::unique_ptr<Machine> load()
{
  const auto bytes = encodeBlob(program());
  REQUIRE(bytes.has_value());
  auto machine = loadBlob(*bytes);
  REQUIRE(machine.has_value());
  return std::move(*machine);
}

std::size_t frame(Machine& machine, std::int64_t step)
{
  auto failures = std::size_t{0};
  if (!machine.begin().has_value()) {
    ++failures;
  }
  for (auto slot = std::uint32_t{0}; slot < SOURCE_COUNT; ++slot) {
    if (!machine.writeLength(slot, step + slot).has_value()) {
      ++failures;
    }
  }
  if (!machine.commit().has_value()) {
    ++failures;
  }
  for (auto slot = SOURCE_COUNT; slot < SOURCE_COUNT + DERIVED_COUNT; ++slot) {
    if (!machine.number(slot).has_value()) {
      ++failures;
    }
  }
  return failures;
}
}

TEST_CASE("frames of numeric source writes and commits allocate nothing after "
          "warm-up",
          "[runtime-vm][alloc]")
{
  auto machine = load();
  for (auto step = std::size_t{0}; step < WARM_UP_FRAMES; ++step) {
    static_cast<void>(frame(*machine, static_cast<std::int64_t>(step)));
  }

  const auto before = nacar::test::allocationCount();
  auto failures = std::size_t{0};
  for (auto step = std::size_t{0}; step < FRAMES; ++step) {
    failures += frame(*machine, static_cast<std::int64_t>(step));
  }
  const auto allocated = nacar::test::allocationCount() - before;

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE(
    "the allocation counter sees a heap allocation made inside a frame loop")
{
  auto machine = load();
  const auto before = nacar::test::allocationCount();
  for (auto step = std::size_t{0}; step < WARM_UP_FRAMES; ++step) {
    const auto grown =
        std::vector<std::int64_t>(64, static_cast<std::int64_t>(step));
    const std::int64_t* volatile sink = grown.data();
    CHECK(sink != nullptr);
    static_cast<void>(frame(*machine, static_cast<std::int64_t>(step)));
  }
  CHECK(nacar::test::allocationCount() > before);
}
