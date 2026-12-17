#pragma once

#include "runtime/catalog/element-catalog.hxx"

#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::vm
{
inline constexpr std::uint32_t MAX_BLOB_BYTES = (1U << 24U) + (1U << 20U);
inline constexpr std::uint32_t MAX_SLOTS = 1U << 16U;
inline constexpr std::uint32_t MAX_CONSTANTS = 1U << 16U;
inline constexpr std::uint32_t MAX_STRING_BYTES = 1U << 20U;
inline constexpr std::uint32_t MAX_CODE_INSTRUCTIONS = 1U << 20U;
inline constexpr std::uint32_t MAX_BINDINGS = 1U << 16U;
inline constexpr std::uint32_t MAX_DEPENDENCIES = 1U << 20U;
inline constexpr std::uint32_t MAX_STACK_DEPTH = 64;
inline constexpr std::uint32_t MAX_ELEMENTS = 1U << 14U;
inline constexpr std::uint32_t NO_PARENT =
    std::numeric_limits<std::uint32_t>::max();

enum class ValueType : std::uint8_t
{
  boolean = 1,
  string = 2,
  length = 3,
  duration = 4,
  color = 5
};

enum class Opcode : std::uint8_t
{
  pushConstant = 1,
  load = 2,
  add = 3,
  subtract = 4,
  negate = 5,
  multiply = 6,
  divide = 7,
  equal = 8,
  notEqual = 9,
  less = 10,
  lessEqual = 11,
  greater = 12,
  greaterEqual = 13,
  logicalNot = 14,
  logicalAnd = 15,
  logicalOr = 16,
  concatenate = 17,
  jump = 18,
  jumpIfFalse = 19
};

struct Instruction
{
  Opcode opcode = Opcode::pushConstant;
  ValueType type = ValueType::boolean;
  std::uint32_t operand = 0;

  friend bool operator==(const Instruction&, const Instruction&) = default;
};

struct Constant
{
  ValueType type = ValueType::boolean;
  std::int64_t number = 0;
  std::string text;

  friend bool operator==(const Constant&, const Constant&) = default;
};

struct BindingSpec
{
  std::uint32_t target = 0;
  std::uint32_t codeBegin = 0;
  std::uint32_t codeCount = 0;
  std::uint32_t dependencyBegin = 0;
  std::uint32_t dependencyCount = 0;

  friend bool operator==(const BindingSpec&, const BindingSpec&) = default;
};

enum class ElementRole : std::uint8_t
{
  visual = 0,
  state = 1
};

struct Element
{
  std::optional<std::uint32_t> catalogIndex;
  std::uint32_t parent = NO_PARENT;
  std::uint32_t firstSlot = 0;
  std::uint32_t explicitMask = 0;
  ElementRole role = ElementRole::visual;

  friend bool operator==(const Element&, const Element&) = default;
};

struct Program
{
  std::vector<ValueType> slotTypes;
  std::vector<std::uint32_t> groups;
  std::vector<Constant> constants;
  std::vector<Instruction> code;
  std::vector<BindingSpec> bindings;
  std::vector<std::uint32_t> dependencies;
  std::vector<Element> elements;
};

std::string_view mnemonicOf(Opcode opcode);
ValueType catalogValueType(catalog::PropertyType type);
std::string_view nameOf(ValueType type);
bool explicitMaskFits(const Element& element);
}
