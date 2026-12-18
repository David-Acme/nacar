#include "runtime/vm/verifier.hxx"

#include "runtime/catalog/element-catalog.hxx"
#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <cstddef>
#include <cstdint>
#include <map>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::vm
{
namespace
{
constexpr auto INSTRUCTION_BYTES = std::uint32_t{8};
constexpr auto MAX_COLOR_VALUE = std::int64_t{0xFFFFFFFF};

using Stack = std::vector<ValueType>;

bool isValueType(ValueType type)
{
  return type == ValueType::boolean || type == ValueType::string ||
         type == ValueType::length || type == ValueType::duration ||
         type == ValueType::color;
}

bool isUnit(ValueType type)
{
  return type == ValueType::length || type == ValueType::duration;
}

Result<void> checkCount(std::size_t count, std::size_t limit,
                        const ErrorDefinition& code)
{
  if (count > limit) {
    return fail(code, std::to_string(count) + " entries");
  }
  return {};
}

Result<void> verifyCounts(const Program& program)
{
  if (auto checked = checkCount(program.slotTypes.size(), MAX_SLOTS,
                                vm_errors::TOO_MANY_SLOTS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(program.constants.size(), MAX_CONSTANTS,
                                vm_errors::TOO_MANY_CONSTANTS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(program.code.size(), MAX_CODE_INSTRUCTIONS,
                                vm_errors::TOO_MANY_INSTRUCTIONS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(program.bindings.size(), MAX_BINDINGS,
                                vm_errors::TOO_MANY_BINDINGS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(program.dependencies.size(), MAX_DEPENDENCIES,
                                vm_errors::TOO_MANY_DEPENDENCIES);
      !checked) {
    return checked;
  }
  return checkCount(program.elements.size(), MAX_ELEMENTS,
                    vm_errors::TOO_MANY_ELEMENTS);
}

Result<void> verifySlots(const Program& program)
{
  const auto slots = program.slotTypes.size();
  if (program.groups.size() != slots) {
    return fail(vm_errors::BAD_INDEX, "one group per slot");
  }
  for (auto slot = std::size_t{0}; slot < slots; ++slot) {
    if (!isValueType(program.slotTypes[slot])) {
      return fail(vm_errors::BAD_TYPE_TAG, "slot " + std::to_string(slot));
    }
    const auto group = program.groups[slot];
    if (group >= slots || program.groups[group] != group) {
      return fail(vm_errors::BAD_INDEX,
                  "group of slot " + std::to_string(slot));
    }
    if (program.slotTypes[group] != program.slotTypes[slot]) {
      return fail(vm_errors::TYPE_MISMATCH,
                  "slot " + std::to_string(slot) + " and its group");
    }
  }
  return {};
}

Result<void> verifyElements(const Program& program)
{
  const auto slots = program.slotTypes.size();
  if (program.elements.empty()) {
    if (slots != 0) {
      return fail(vm_errors::BAD_ELEMENT_TREE, "slots without elements");
    }
    return {};
  }
  if (program.elements.front().firstSlot != 0) {
    return fail(vm_errors::BAD_ELEMENT_SLOTS, "element 0 does not start at 0");
  }
  const auto catalogs = catalog::catalogElements();
  auto chain = std::vector<std::uint32_t>{};
  for (auto index = std::uint32_t{0}; index < program.elements.size();
       ++index) {
    const auto& element = program.elements[index];
    const auto end = index + 1 < program.elements.size()
                         ? program.elements[index + 1].firstSlot
                         : slots;
    const auto where = "element " + std::to_string(index);
    if (end < element.firstSlot || end > slots) {
      return fail(vm_errors::BAD_ELEMENT_SLOTS, where);
    }
    if (!explicitMaskFits(element)) {
      return fail(vm_errors::BAD_ELEMENT_MASK, where);
    }
    if (element.role == ElementRole::state && element.catalogIndex) {
      return fail(vm_errors::BAD_ELEMENT_ROLE, where + " is a state with a "
                                                       "catalog kind");
    }
    if (element.parent == NO_PARENT) {
      chain.clear();
    }
    else {
      if (element.parent >= index) {
        return fail(vm_errors::BAD_ELEMENT_TREE,
                    where + " is before its parent");
      }
      if (program.elements[element.parent].role == ElementRole::state) {
        return fail(vm_errors::BAD_ELEMENT_ROLE, where + " is a child of a "
                                                         "state");
      }
      while (!chain.empty() && chain.back() != element.parent) {
        chain.pop_back();
      }
      if (chain.empty()) {
        return fail(vm_errors::BAD_ELEMENT_TREE,
                    where + " is not in pre-order");
      }
    }
    chain.push_back(index);
    if (!element.catalogIndex) {
      continue;
    }
    if (element.parent == NO_PARENT) {
      return fail(vm_errors::BAD_ELEMENT_TREE,
                  where + " is a root but not a component");
    }
    if (*element.catalogIndex >= catalogs.size()) {
      return fail(vm_errors::BAD_ELEMENT_KIND, where);
    }
    const auto& properties = catalogs[*element.catalogIndex].properties;
    if (end - element.firstSlot != properties.size()) {
      return fail(vm_errors::BAD_ELEMENT_SLOTS, where);
    }
    for (auto local = std::size_t{0}; local < properties.size(); ++local) {
      const auto slot = element.firstSlot + local;
      if (program.slotTypes[slot] != catalogValueType(properties[local].type)) {
        return fail(vm_errors::TYPE_MISMATCH, where);
      }
    }
  }
  return {};
}

Result<void> verifyConstants(const Program& program)
{
  for (const auto& constant : program.constants) {
    if (!isValueType(constant.type)) {
      return fail(vm_errors::BAD_CONSTANT);
    }
    if (constant.type == ValueType::boolean && constant.number != 0 &&
        constant.number != 1) {
      return fail(vm_errors::BAD_CONSTANT);
    }
    if (constant.type == ValueType::color &&
        (constant.number < 0 || constant.number > MAX_COLOR_VALUE)) {
      return fail(vm_errors::BAD_CONSTANT);
    }
  }
  return {};
}

Result<void>
verifyBindingTables(const Program& program,
                    std::vector<std::optional<std::uint32_t>>& writers)
{
  const auto slots = program.slotTypes.size();
  const auto codeSize = program.code.size();
  const auto dependencySize = program.dependencies.size();
  for (const auto slot : program.dependencies) {
    if (slot >= slots) {
      return fail(vm_errors::BAD_INDEX, "dependency " + std::to_string(slot));
    }
  }
  for (auto index = std::size_t{0}; index < program.bindings.size(); ++index) {
    const auto& binding = program.bindings[index];
    const auto name = "binding " + std::to_string(index);
    if (binding.target >= slots ||
        program.groups[binding.target] != binding.target) {
      return fail(vm_errors::BAD_INDEX, name + " target");
    }
    if (binding.codeBegin > codeSize ||
        binding.codeCount > codeSize - binding.codeBegin) {
      return fail(vm_errors::BAD_INDEX, name + " code");
    }
    if (binding.dependencyBegin > dependencySize ||
        binding.dependencyCount > dependencySize - binding.dependencyBegin) {
      return fail(vm_errors::BAD_INDEX, name + " dependencies");
    }
    if (writers[binding.target]) {
      return fail(vm_errors::DUPLICATE_WRITER,
                  "slot " + std::to_string(binding.target));
    }
    writers[binding.target] = static_cast<std::uint32_t>(index);
  }
  return {};
}

class CodeVerifier
{
public:
  CodeVerifier(const Program& program, const BindingSpec& binding)
      : program_{program}, binding_{binding}
  {
    stack_.reserve(MAX_STACK_DEPTH);
  }

  Result<void> run()
  {
    const auto end = binding_.codeBegin + binding_.codeCount;
    for (auto index = binding_.codeBegin; index <= end; ++index) {
      if (const auto found = pending_.find(index); found != pending_.end()) {
        if (reachable_) {
          if (auto merged = agree(found->second); !merged) {
            return merged;
          }
        }
        stack_ = found->second;
        reachable_ = true;
      }
      if (index == end) {
        break;
      }
      if (!reachable_) {
        return fail(vm_errors::BAD_JUMP,
                    "instruction " + std::to_string(index) + " is unreachable");
      }
      if (auto step = execute(index, end); !step) {
        return step;
      }
    }
    if (!reachable_ || stack_.size() != 1) {
      return fail(vm_errors::STACK_RESIDUE, "the program leaves " +
                                                std::to_string(stack_.size()) +
                                                " values");
    }
    if (stack_.front() != program_.slotTypes[binding_.target]) {
      return fail(vm_errors::TYPE_MISMATCH, "the result of a binding");
    }
    return {};
  }

private:
  Result<void> agree(const Stack& other) const
  {
    if (other.size() != stack_.size()) {
      return fail(vm_errors::STACK_RESIDUE, "two paths reach one jump target");
    }
    if (other != stack_) {
      return fail(vm_errors::TYPE_MISMATCH, "two paths reach one jump target");
    }
    return {};
  }

  Result<void> push(ValueType type)
  {
    if (stack_.size() == MAX_STACK_DEPTH) {
      return fail(vm_errors::STACK_OVERFLOW,
                  "more than " + std::to_string(MAX_STACK_DEPTH) + " values");
    }
    stack_.push_back(type);
    return {};
  }

  Result<void> pop(ValueType expected)
  {
    if (stack_.empty()) {
      return fail(vm_errors::STACK_UNDERFLOW);
    }
    if (stack_.back() != expected) {
      return fail(vm_errors::TYPE_MISMATCH, "an operand");
    }
    stack_.pop_back();
    return {};
  }

  Result<void> popBinary(ValueType expected)
  {
    if (auto second = pop(expected); !second) {
      return second;
    }
    return pop(expected);
  }

  Result<void> jumpTarget(std::uint32_t operand, std::uint32_t index,
                          std::uint32_t end, std::uint32_t& target) const
  {
    if (operand % INSTRUCTION_BYTES != 0) {
      return fail(vm_errors::BAD_JUMP, "offset " + std::to_string(operand));
    }
    target = operand / INSTRUCTION_BYTES;
    if (target <= index || target > end) {
      return fail(vm_errors::BAD_JUMP, "target " + std::to_string(target));
    }
    return {};
  }

  Result<void> addPending(std::uint32_t target)
  {
    if (const auto found = pending_.find(target); found != pending_.end()) {
      return agree(found->second);
    }
    pending_.emplace(target, stack_);
    return {};
  }

  Result<void> execute(std::uint32_t index, std::uint32_t end)
  {
    const auto& instruction = program_.code[index];
    const auto type = instruction.type;
    switch (instruction.opcode) {
      case Opcode::pushConstant: {
        if (instruction.operand >= program_.constants.size()) {
          return fail(vm_errors::BAD_INDEX, "constant");
        }
        const auto constant = program_.constants[instruction.operand].type;
        if (constant != type) {
          return fail(vm_errors::TYPE_MISMATCH, "a constant");
        }
        return push(constant);
      }
      case Opcode::load: {
        const auto slot = instruction.operand;
        if (slot >= program_.slotTypes.size() ||
            program_.groups[slot] != slot) {
          return fail(vm_errors::BAD_INDEX, "slot " + std::to_string(slot));
        }
        if (program_.slotTypes[slot] != type) {
          return fail(vm_errors::TYPE_MISMATCH, "a slot");
        }
        return push(type);
      }
      case Opcode::add:
      case Opcode::subtract:
      case Opcode::multiply:
      case Opcode::divide:
        if (!isUnit(type)) {
          return fail(vm_errors::TYPE_MISMATCH, "arithmetic");
        }
        if (auto operands = popBinary(type); !operands) {
          return operands;
        }
        return push(type);
      case Opcode::negate:
        if (!isUnit(type)) {
          return fail(vm_errors::TYPE_MISMATCH, "negation");
        }
        if (auto operand = pop(type); !operand) {
          return operand;
        }
        return push(type);
      case Opcode::equal:
      case Opcode::notEqual:
        if (auto operands = popBinary(type); !operands) {
          return operands;
        }
        return push(ValueType::boolean);
      case Opcode::less:
      case Opcode::lessEqual:
      case Opcode::greater:
      case Opcode::greaterEqual:
        if (!isUnit(type)) {
          return fail(vm_errors::TYPE_MISMATCH, "ordering");
        }
        if (auto operands = popBinary(type); !operands) {
          return operands;
        }
        return push(ValueType::boolean);
      case Opcode::logicalNot:
        if (type != ValueType::boolean) {
          return fail(vm_errors::TYPE_MISMATCH, "not");
        }
        if (auto operand = pop(type); !operand) {
          return operand;
        }
        return push(ValueType::boolean);
      case Opcode::logicalAnd:
      case Opcode::logicalOr:
        if (type != ValueType::boolean) {
          return fail(vm_errors::TYPE_MISMATCH, "logic");
        }
        if (auto operands = popBinary(type); !operands) {
          return operands;
        }
        return push(ValueType::boolean);
      case Opcode::concatenate:
        if (type != ValueType::string) {
          return fail(vm_errors::TYPE_MISMATCH, "concatenation");
        }
        if (auto operands = popBinary(type); !operands) {
          return operands;
        }
        return push(ValueType::string);
      case Opcode::jump: {
        auto target = std::uint32_t{0};
        if (auto checked = jumpTarget(instruction.operand, index, end, target);
            !checked) {
          return checked;
        }
        if (auto added = addPending(target); !added) {
          return added;
        }
        stack_.clear();
        reachable_ = false;
        return {};
      }
      case Opcode::jumpIfFalse: {
        auto target = std::uint32_t{0};
        if (auto checked = jumpTarget(instruction.operand, index, end, target);
            !checked) {
          return checked;
        }
        if (type != ValueType::boolean) {
          return fail(vm_errors::TYPE_MISMATCH, "a condition");
        }
        if (auto operand = pop(type); !operand) {
          return operand;
        }
        return addPending(target);
      }
    }
    return fail(vm_errors::BAD_OPCODE);
  }

  const Program& program_;
  const BindingSpec& binding_;
  Stack stack_;
  std::map<std::uint32_t, Stack> pending_;
  bool reachable_ = true;
};

Result<reactive::FrozenGraph>
freezeGraph(const Program& program,
            const std::vector<std::optional<std::uint32_t>>& writers,
            std::vector<reactive::CellId>& cellOfSlot)
{
  auto builder = reactive::GraphBuilder{};
  const auto slots = program.slotTypes.size();
  cellOfSlot.assign(slots, NO_CELL);
  for (auto slot = std::size_t{0}; slot < slots; ++slot) {
    if (program.groups[slot] == slot && !writers[slot]) {
      cellOfSlot[slot] = builder.addSource();
    }
  }
  auto cellOfBinding = std::vector<reactive::CellId>{};
  cellOfBinding.reserve(program.bindings.size());
  for (auto index = std::size_t{0}; index < program.bindings.size(); ++index) {
    cellOfBinding.push_back(
        builder.addDerived(static_cast<reactive::BindingIndex>(index)));
  }
  for (auto slot = std::size_t{0}; slot < slots; ++slot) {
    if (const auto writer = writers[slot]; writer) {
      cellOfSlot[slot] = cellOfBinding[*writer];
    }
  }
  for (auto slot = std::size_t{0}; slot < slots; ++slot) {
    cellOfSlot[slot] = cellOfSlot[program.groups[slot]];
  }
  for (auto index = std::size_t{0}; index < program.bindings.size(); ++index) {
    const auto& binding = program.bindings[index];
    for (auto offset = std::uint32_t{0}; offset < binding.dependencyCount;
         ++offset) {
      const auto slot = program.dependencies[binding.dependencyBegin + offset];
      builder.addEdge(cellOfSlot[slot], cellOfBinding[index]);
    }
  }
  auto frozen = builder.freeze();
  if (!frozen) {
    return fail(vm_errors::BINDING_CYCLE);
  }
  return std::move(*frozen);
}
}

Result<VerifiedGraph> verifyProgram(const Program& program)
{
  if (auto counted = verifyCounts(program); !counted) {
    return tl::unexpected(counted.error());
  }
  if (auto slots = verifySlots(program); !slots) {
    return tl::unexpected(slots.error());
  }
  if (auto elements = verifyElements(program); !elements) {
    return tl::unexpected(elements.error());
  }
  if (auto constants = verifyConstants(program); !constants) {
    return tl::unexpected(constants.error());
  }
  auto writers =
      std::vector<std::optional<std::uint32_t>>(program.slotTypes.size());
  if (auto tables = verifyBindingTables(program, writers); !tables) {
    return tl::unexpected(tables.error());
  }
  for (const auto& binding : program.bindings) {
    auto code = CodeVerifier{program, binding};
    if (auto verified = code.run(); !verified) {
      return tl::unexpected(verified.error());
    }
  }
  auto verified = VerifiedGraph{};
  auto graph = freezeGraph(program, writers, verified.cellOfSlot);
  if (!graph) {
    return tl::unexpected(graph.error());
  }
  verified.graph = std::move(*graph);
  return verified;
}
}
