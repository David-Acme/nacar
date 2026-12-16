#include "compiler/check/check.hxx"
#include "compiler/check/checker.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/check/type-rules.hxx"
#include "compiler/emit/emit-errors.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/program.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::emit
{
std::optional<check::Type> Emitter::propertyType(std::uint32_t element,
                                                 std::uint32_t local) const
{
  const auto& info = model_.elements[element];
  if (info.type.kind == check::ElementKind::catalog) {
    const auto properties =
        catalog::catalogElements()[info.type.index].properties;
    return check::Type{.kind = check::typeKindOf(properties[local].type)};
  }
  if (info.type.kind != check::ElementKind::component) {
    return std::nullopt;
  }
  const auto& component = model_.components[info.type.index];
  const auto base =
      check::itemBase(component.kind == check::ComponentKind::state);
  if (local < base) {
    return check::Type{.kind = check::TypeKind::length};
  }
  return model_.properties[component.firstProperty + local - base].type;
}

Result<vm::ValueType> Emitter::valueTypeOf(check::Type type,
                                           vm::ValueType context) const
{
  switch (type.kind) {
    case check::TypeKind::boolean:
      return vm::ValueType::boolean;
    case check::TypeKind::string:
      return vm::ValueType::string;
    case check::TypeKind::length:
      return vm::ValueType::length;
    case check::TypeKind::duration:
      return vm::ValueType::duration;
    case check::TypeKind::color:
      return vm::ValueType::color;
    case check::TypeKind::zero:
      return context;
    default:
      return fail(emit_errors::UNSUPPORTED_TYPE);
  }
}

std::optional<std::pair<std::uint32_t, check::Type>>
Emitter::findProperty(std::uint32_t element, std::string_view name) const
{
  const auto& info = model_.elements[element];
  if (info.type.kind == check::ElementKind::catalog) {
    const auto properties =
        catalog::catalogElements()[info.type.index].properties;
    for (auto index = std::size_t{0}; index < properties.size(); ++index) {
      if (properties[index].name == name) {
        return std::pair{static_cast<std::uint32_t>(index),
                         check::Type{.kind = check::typeKindOf(
                                         properties[index].type)}};
      }
    }
    return std::nullopt;
  }
  if (info.type.kind != check::ElementKind::component) {
    return std::nullopt;
  }
  const auto component = info.type.index;
  const auto isState =
      model_.components[component].kind == check::ComponentKind::state;
  if (!isState) {
    const auto items =
        catalog::catalogElements()[catalog::ITEM_ELEMENT].properties;
    for (auto index = std::size_t{0}; index < items.size(); ++index) {
      if (items[index].name == name) {
        return std::pair{static_cast<std::uint32_t>(index),
                         check::Type{.kind = check::TypeKind::length}};
      }
    }
  }
  const auto found = propertyOwner_.find(std::pair{component, name});
  if (found == propertyOwner_.end()) {
    return std::nullopt;
  }
  const auto property = found->second;
  return std::pair{check::itemBase(isState) +
                       (property - model_.components[component].firstProperty),
                   model_.properties[property].type};
}

bool Emitter::isOpaque(std::uint32_t element) const
{
  const auto kind = model_.elements[element].type.kind;
  return kind == check::ElementKind::opaque ||
         kind == check::ElementKind::unknown;
}

Emitter::Name Emitter::resolveHead(std::uint32_t element, std::string_view text)
{
  const auto component = model_.elements[element].component;
  const auto isState =
      model_.components[component].kind == check::ComponentKind::state;
  if (!isState) {
    if (const auto found = idOwner_.find(std::pair{component, text});
        found != idOwner_.end()) {
      return Name{.kind = Name::Kind::element, .element = found->second};
    }
  }
  if (isOpaque(element)) {
    return Name{.kind = Name::Kind::opaque, .element = element};
  }
  if (const auto own = findProperty(element, text)) {
    return Name{.kind = Name::Kind::property,
                .element = element,
                .local = own->first,
                .type = own->second};
  }
  const auto root = model_.components[component].root;
  if (root != element) {
    if (const auto inherited = findProperty(root, text)) {
      return Name{.kind = Name::Kind::property,
                  .element = root,
                  .local = inherited->first,
                  .type = inherited->second};
    }
  }
  for (const auto& import : model_.imports) {
    if (nameText(import) == text) {
      return Name{.kind = Name::Kind::importedValue};
    }
  }
  for (const auto& declared : model_.components) {
    if (nameText(declared.name) == text) {
      return Name{.kind = Name::Kind::componentValue};
    }
  }
  return Name{};
}

Result<Emitter::Name> Emitter::resolveMember(const Name& current,
                                             std::string_view text)
{
  if (current.kind == Name::Kind::property) {
    return fail(emit_errors::UNRESOLVED_NAME, std::string{text});
  }
  if (current.kind != Name::Kind::element) {
    return current;
  }
  if (isOpaque(current.element)) {
    return Name{.kind = Name::Kind::opaque, .element = current.element};
  }
  const auto found = findProperty(current.element, text);
  if (!found) {
    return fail(emit_errors::UNRESOLVED_NAME, std::string{text});
  }
  return Name{.kind = Name::Kind::property,
              .element = current.element,
              .local = found->first,
              .type = found->second};
}

Result<Emitter::Name> Emitter::resolvePath(std::uint32_t element,
                                           const check::Cursor& node)
{
  auto children = check::ChildStream{node};
  auto current = Name{};
  auto first = true;
  while (!children.done()) {
    const auto child = children.next();
    if (!check::isToken(child) ||
        check::tokenKindOf(child) != syntax::TokenKind::identifier) {
      continue;
    }
    const auto text = check::tokenTextOf(child);
    if (first) {
      current = resolveHead(element, text);
      first = false;
      continue;
    }
    auto member = resolveMember(current, text);
    if (!member) {
      return tl::unexpected(member.error());
    }
    current = *member;
  }
  return current;
}
}
