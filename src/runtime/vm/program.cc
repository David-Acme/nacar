#include "runtime/vm/program.hxx"

#include "runtime/catalog/element-catalog.hxx"

#include <cstddef>
#include <cstdint>
#include <string_view>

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

bool explicitMaskFits(const Element& element)
{
  const auto catalogs = catalog::catalogElements();
  if (element.catalogIndex && *element.catalogIndex >= catalogs.size()) {
    return true;
  }
  if (element.catalogIndex) {
    const auto count = catalogs[*element.catalogIndex].properties.size();
    const auto allowed = (std::uint32_t{1} << count) - 1U;
    return (element.explicitMask & ~allowed) == 0;
  }
  if (element.role == ElementRole::state) {
    return element.explicitMask == 0;
  }
  const auto count = static_cast<std::size_t>(catalog::ITEM_PROPERTY_COUNT);
  const auto allowed = (std::uint32_t{1} << count) - 1U;
  return (element.explicitMask & ~allowed) == 0;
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

}
