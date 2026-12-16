#include "runtime/vm/program.hxx"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace nacar::vm
{
std::string_view mnemonicOf(Opcode opcode)
{
  switch (opcode) {
    case Opcode::pushConstant:
      return "push";
    case Opcode::load:
      return "load";
    case Opcode::add:
      return "add";
    case Opcode::subtract:
      return "sub";
    case Opcode::negate:
      return "neg";
    case Opcode::multiply:
      return "mul";
    case Opcode::divide:
      return "div";
    case Opcode::equal:
      return "eq";
    case Opcode::notEqual:
      return "ne";
    case Opcode::less:
      return "lt";
    case Opcode::lessEqual:
      return "le";
    case Opcode::greater:
      return "gt";
    case Opcode::greaterEqual:
      return "ge";
    case Opcode::logicalNot:
      return "not";
    case Opcode::logicalAnd:
      return "and";
    case Opcode::logicalOr:
      return "or";
    case Opcode::concatenate:
      return "concat";
    case Opcode::jump:
      return "jump";
    case Opcode::jumpIfFalse:
      return "jumpfalse";
  }
  return "?";
}

std::string_view nameOf(ValueType type)
{
  switch (type) {
    case ValueType::boolean:
      return "bool";
    case ValueType::string:
      return "string";
    case ValueType::length:
      return "length";
    case ValueType::duration:
      return "duration";
    case ValueType::color:
      return "color";
  }
  return "?";
}

namespace
{
struct CatalogDefault
{
  ValueType type = ValueType::boolean;
  std::int64_t number = 0;
  std::string_view text;

  friend bool operator==(const CatalogDefault&,
                         const CatalogDefault&) = default;
};

}

ValueType catalogValueType(catalog::PropertyType type)
{
  switch (type) {
    case catalog::PropertyType::boolean:
      return ValueType::boolean;
    case catalog::PropertyType::string:
      return ValueType::string;
    case catalog::PropertyType::length:
      return ValueType::length;
    case catalog::PropertyType::color:
      return ValueType::color;
  }
  return ValueType::boolean;
}

std::optional<std::uint32_t> findDefaultConflict(const Program& program)
{
  const auto slots = program.slotTypes.size();
  if (program.groups.size() != slots) {
    return std::nullopt;
  }
  auto derived = std::vector<bool>(slots, false);
  for (const auto& binding : program.bindings) {
    if (binding.target < slots) {
      derived[program.groups[binding.target]] = true;
    }
  }
  const auto catalogs = catalog::catalogElements();
  auto defaults = std::vector<std::optional<CatalogDefault>>(slots);
  for (const auto& element : program.elements) {
    if (!element.catalogIndex || *element.catalogIndex >= catalogs.size()) {
      continue;
    }
    const auto& properties = catalogs[*element.catalogIndex].properties;
    for (auto local = std::size_t{0}; local < properties.size(); ++local) {
      const auto slot = element.firstSlot + local;
      if (slot >= slots || program.groups[slot] >= slots ||
          derived[program.groups[slot]]) {
        continue;
      }
      const auto group = program.groups[slot];
      const auto& property = properties[local];
      const auto value = CatalogDefault{.type = catalogValueType(property.type),
                                        .number = property.defaultNumber,
                                        .text = property.defaultText};
      if (!defaults[group]) {
        defaults[group] = value;
      }
      else if (!(*defaults[group] == value)) {
        return static_cast<std::uint32_t>(slot);
      }
    }
  }
  return std::nullopt;
}
}
