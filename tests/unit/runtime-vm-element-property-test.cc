#include "property.hxx"
#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/verifier.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <vector>

namespace
{
using nacar::catalog::catalogElements;
using nacar::test::SeededRandom;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;
using nacar::vm::catalogValueType;
using nacar::vm::decodeBlob;
using nacar::vm::Element;
using nacar::vm::encodeBlob;
using nacar::vm::NO_PARENT;
using nacar::vm::Program;
using nacar::vm::ValueType;
using nacar::vm::verifyProgram;

constexpr auto PROPERTY_SEED = std::uint64_t{0xE1E3E47};
constexpr auto MAX_ELEMENTS_PER_CASE = std::size_t{8};
constexpr auto ROOT_ONE_IN = std::size_t{6};
constexpr auto CATALOG_ONE_IN = std::size_t{3};
constexpr auto COMPONENT_MAX_SLOTS = std::size_t{2};
constexpr auto MUTATION_ONE_IN = std::size_t{2};
constexpr auto VALUE_TYPES = std::size_t{4};

ValueType randomType(SeededRandom& random)
{
  switch (random.below(VALUE_TYPES)) {
    case 0:
      return ValueType::boolean;
    case 1:
      return ValueType::string;
    case 2:
      return ValueType::color;
    default:
      return ValueType::length;
  }
}

Program generate(SeededRandom& random)
{
  auto program = Program{};
  const auto catalogs = catalogElements();
  auto stack = std::vector<std::uint32_t>{};
  const auto count = std::size_t{1} + random.below(MAX_ELEMENTS_PER_CASE);
  auto firstSlot = std::uint32_t{0};
  for (auto index = std::uint32_t{0}; index < count; ++index) {
    auto element = Element{};
    if (stack.empty() || random.below(ROOT_ONE_IN) == 0) {
      stack.clear();
    }
    else {
      stack.resize(stack.size() - random.below(stack.size()));
      element.parent = stack.back();
    }
    if (element.parent != NO_PARENT && random.below(CATALOG_ONE_IN) != 0) {
      element.catalogIndex =
          static_cast<std::uint32_t>(random.below(catalogs.size()));
    }
    element.firstSlot = firstSlot;
    stack.push_back(index);
    const auto slots = element.catalogIndex
                           ? catalogs[*element.catalogIndex].properties.size()
                           : random.below(COMPONENT_MAX_SLOTS + 1);
    for (auto local = std::size_t{0}; local < slots; ++local) {
      program.slotTypes.push_back(
          element.catalogIndex
              ? catalogValueType(
                    catalogs[*element.catalogIndex].properties[local].type)
              : randomType(random));
    }
    firstSlot += static_cast<std::uint32_t>(slots);
    program.elements.push_back(element);
  }
  for (auto slot = std::uint32_t{0}; slot < program.slotTypes.size(); ++slot) {
    program.groups.push_back(slot);
  }
  if (random.below(MUTATION_ONE_IN) == 0) {
    auto& element = program.elements[random.below(program.elements.size())];
    switch (random.below(5)) {
      case 0:
        element.parent = static_cast<std::uint32_t>(
            random.below(program.elements.size() + 1));
        break;
      case 1:
        if (element.firstSlot > 0 && random.below(2) == 0) {
          --element.firstSlot;
        }
        else {
          ++element.firstSlot;
        }
        break;
      case 2: {
        const auto pick = random.below(catalogs.size() + 2);
        if (pick == catalogs.size()) {
          element.catalogIndex = std::nullopt;
        }
        else {
          element.catalogIndex = static_cast<std::uint32_t>(pick);
        }
        break;
      }
      case 3:
        if (!program.slotTypes.empty()) {
          program.slotTypes[random.below(program.slotTypes.size())] =
              randomType(random);
        }
        break;
      default:
        if (program.elements.size() > 1) {
          program.elements.pop_back();
        }
        break;
    }
  }
  return program;
}

struct OnChainParams
{
  const Program& program;
  std::uint32_t target = 0;
  std::uint32_t from = 0;
};

bool onChain(OnChainParams params)
{
  const auto [program, target, from] = params;
  auto current = from;
  while (true) {
    if (current == target) {
      return true;
    }
    const auto parent = program.elements[current].parent;
    if (parent == NO_PARENT || parent >= current) {
      return false;
    }
    current = parent;
  }
}

bool oracleValid(const Program& program)
{
  const auto slots = program.slotTypes.size();
  const auto count = program.elements.size();
  if (count == 0) {
    return slots == 0;
  }
  if (program.elements[0].firstSlot != 0) {
    return false;
  }
  const auto catalogs = catalogElements();
  for (auto index = std::uint32_t{0}; index < count; ++index) {
    const auto& element = program.elements[index];
    const auto end = index + 1 < count ? program.elements[index + 1].firstSlot
                                       : static_cast<std::uint32_t>(slots);
    if (end < element.firstSlot || end > slots) {
      return false;
    }
    if (element.parent == NO_PARENT) {
      if (element.catalogIndex) {
        return false;
      }
    }
    else if (element.parent >= index ||
             !onChain(OnChainParams{.program = program,
                                    .target = element.parent,
                                    .from = index - 1})) {
      return false;
    }
    if (!element.catalogIndex) {
      continue;
    }
    if (*element.catalogIndex >= catalogs.size()) {
      return false;
    }
    const auto& properties = catalogs[*element.catalogIndex].properties;
    if (end - element.firstSlot != properties.size()) {
      return false;
    }
    for (auto local = std::size_t{0}; local < properties.size(); ++local) {
      const auto slot = element.firstSlot + local;
      if (program.slotTypes[slot] != catalogValueType(properties[local].type)) {
        return false;
      }
    }
  }
  return true;
}

std::optional<std::string> check(const Program& program)
{
  const auto expected = oracleValid(program);
  if (verifyProgram(program).has_value() != expected) {
    return std::string{expected
                           ? "the verifier rejects a valid element tree"
                           : "the verifier accepts an invalid element tree"};
  }
  if (!expected) {
    return std::nullopt;
  }
  const auto bytes = encodeBlob(program);
  if (!bytes) {
    return std::string{"a valid element tree does not encode"};
  }
  const auto decoded = decodeBlob(*bytes);
  if (!decoded || decoded->elements != program.elements ||
      decoded->slotTypes != program.slotTypes ||
      decoded->groups != program.groups) {
    return std::string{"the blob round trip changes the element tree"};
  }
  return std::nullopt;
}
}

TEST_CASE(
    "element trees verify exactly when the independent oracle accepts them",
    "[runtime-vm][property]")
{
  checkProperty(
      PropertySpec{.name = "runtime-vm element trees",
                   .seed = PROPERTY_SEED,
                   .generate =
                       [](SeededRandom& random) { return generate(random); },
                   .check = [](const Program& input) { return check(input); }});
}
