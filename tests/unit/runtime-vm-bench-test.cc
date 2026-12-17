#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/test/seeded-random.hxx>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::test::SeededRandom;
using nacar::vm::BindingSpec;
using nacar::vm::Element;
using nacar::vm::encodeBlob;
using nacar::vm::Instruction;
using nacar::vm::loadBlob;
using nacar::vm::Machine;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;

constexpr auto LENGTH = ValueType::length;
constexpr auto BENCH_SEED = std::uint64_t{20261616};
constexpr auto SOURCE_COUNT = std::uint32_t{100};
constexpr auto DERIVED_COUNT = std::uint32_t{1000};
constexpr auto RUNS = std::size_t{5};
constexpr auto FRAMES_PER_RUN = std::size_t{2000};
constexpr auto TARGET_NANOSECONDS_PER_FRAME = 100000.0;

Instruction op(Opcode opcode, std::uint32_t operand = 0)
{
  return Instruction{.opcode = opcode, .type = LENGTH, .operand = operand};
}

Program benchProgram()
{
  auto random = SeededRandom{BENCH_SEED};
  auto program = Program{};
  program.elements = {Element{}};
  const auto slots = SOURCE_COUNT + DERIVED_COUNT;
  program.slotTypes.assign(slots, LENGTH);
  program.groups.resize(slots);
  for (auto slot = std::uint32_t{0}; slot < slots; ++slot) {
    program.groups[slot] = slot;
  }
  for (auto index = std::uint32_t{0}; index < DERIVED_COUNT; ++index) {
    const auto first = static_cast<std::uint32_t>(random.below(SOURCE_COUNT));
    const auto second = static_cast<std::uint32_t>(random.below(SOURCE_COUNT));
    const auto third =
        index == 0
            ? std::uint32_t{0}
            : SOURCE_COUNT + static_cast<std::uint32_t>(random.below(index));
    program.code.push_back(op(Opcode::load, first));
    program.code.push_back(op(Opcode::load, second));
    program.code.push_back(op(Opcode::add));
    program.code.push_back(op(Opcode::load, third));
    program.code.push_back(op(Opcode::add));
    program.dependencies.push_back(first);
    program.dependencies.push_back(second);
    program.dependencies.push_back(third);
    program.bindings.push_back(BindingSpec{.target = SOURCE_COUNT + index,
                                           .codeBegin = index * 5,
                                           .codeCount = 5,
                                           .dependencyBegin = index * 3,
                                           .dependencyCount = 3});
  }
  return program;
}

std::unique_ptr<Machine> loadBench()
{
  const auto bytes = encodeBlob(benchProgram());
  REQUIRE(bytes.has_value());
  auto machine = loadBlob(*bytes);
  REQUIRE(machine.has_value());
  return std::move(*machine);
}

double nanosecondsPerFrame(std::chrono::steady_clock::time_point start)
{
  const auto elapsed = std::chrono::steady_clock::now() - start;
  return static_cast<double>(
             std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed)
                 .count()) /
         static_cast<double>(FRAMES_PER_RUN);
}

std::size_t frameWrites(Machine& machine, std::int64_t step, bool everySource)
{
  auto failures = std::size_t{0};
  if (!machine.begin().has_value()) {
    ++failures;
  }
  const auto source = static_cast<std::uint32_t>(step % SOURCE_COUNT);
  for (auto slot = std::uint32_t{0}; slot < SOURCE_COUNT; ++slot) {
    if (!everySource && slot != source) {
      continue;
    }
    if (!machine.writeLength(slot, step * 7 + slot).has_value()) {
      ++failures;
    }
  }
  if (!machine.commit().has_value()) {
    ++failures;
  }
  return failures;
}

double medianFrameNs(Machine& machine, bool everySource, std::size_t& failures)
{
  auto runs = std::vector<double>{};
  for (auto run = std::size_t{0}; run < RUNS; ++run) {
    const auto start = std::chrono::steady_clock::now();
    for (auto frame = std::size_t{0}; frame < FRAMES_PER_RUN; ++frame) {
      failures +=
          frameWrites(machine,
                      static_cast<std::int64_t>(run * FRAMES_PER_RUN + frame),
                      everySource);
    }
    runs.push_back(nanosecondsPerFrame(start));
  }
  std::ranges::sort(runs);
  return runs[RUNS / 2];
}
}

TEST_CASE("Benchmark: one thousand derived bindings over one hundred sources",
          "[.bench]")
{
  auto machine = loadBench();
  auto failures = std::size_t{0};
  const auto everySource = medianFrameNs(*machine, true, failures);
  const auto oneSource = medianFrameNs(*machine, false, failures);
  const auto bytesPerNode = static_cast<double>(machine->liveBytes()) /
                            static_cast<double>(machine->cellCount());

  WARN("every source changes: median ns per frame (1000 bindings): " +
       std::to_string(everySource));
  WARN("one source changes: median ns per frame: " + std::to_string(oneSource));
  WARN("live bytes per node: " + std::to_string(bytesPerNode));
  CHECK(failures == 0);
  CHECK(everySource < TARGET_NANOSECONDS_PER_FRAME);
}
