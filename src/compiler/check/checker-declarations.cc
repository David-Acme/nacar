#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/check/checker.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "runtime/catalog/element-catalog.hxx"

#include <algorithm>
#include <array>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::check
{
namespace
{
constexpr auto BUILTIN_TYPES =
    std::to_array<std::pair<std::string_view, TypeKind>>(
        {{"bool", TypeKind::boolean},
         {"string", TypeKind::string},
         {"length", TypeKind::length},
         {"duration", TypeKind::duration},
         {"instant", TypeKind::instant},
         {"date", TypeKind::date},
         {"money", TypeKind::money},
         {"color", TypeKind::color}});
}

std::optional<Cursor> firstIdentifier(const Cursor& node)
{
  auto children = ChildStream{node};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child) && tokenKindOf(child) == syntax::TokenKind::identifier) {
      return child;
    }
  }
  return std::nullopt;
}

std::optional<Cursor> identifierAfterToken(const Cursor& node,
                                           syntax::TokenKind token)
{
  auto children = ChildStream{node};
  auto seen = false;
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child)) {
      continue;
    }
    if (seen && tokenKindOf(child) == syntax::TokenKind::identifier) {
      return child;
    }
    seen = seen || tokenKindOf(child) == token;
  }
  return std::nullopt;
}

std::optional<Cursor> firstExpression(const Cursor& node)
{
  auto children = ChildStream{node};
  while (!children.done()) {
    const auto child = children.next();
    if (isNode(child) && isExpressionKind(nodeKindOf(child))) {
      return child;
    }
  }
  return std::nullopt;
}

std::uint32_t itemBase(bool state)
{
  return state ? 0U : catalog::ITEM_PROPERTY_COUNT;
}

bool isHandlerName(std::string_view name)
{
  return name.size() > 2 && name.starts_with("on") && name[2] >= 'A' &&
         name[2] <= 'Z';
}

std::string handlerSignalName(std::string_view name)
{
  auto signal = std::string{name.substr(2)};
  signal[0] = static_cast<char>(signal[0] - 'A' + 'a');
  return signal;
}

Result<void> Checker::walkComponent(const Declaration& declaration)
{
  const auto component = declaration.component;
  const auto isState =
      model_.components[component].kind == ComponentKind::state;
  model_.components[component].firstProperty =
      static_cast<std::uint32_t>(model_.properties.size());
  model_.components[component].firstCallable =
      static_cast<std::uint32_t>(model_.callables.size());
  const auto root =
      newElement(ElementInfo{.span = model_.components[component].span,
                             .typeName = model_.components[component].name,
                             .type = ElementType{.kind = ElementKind::component,
                                                 .index = component},
                             .component = component,
                             .root = true});
  if (!root) {
    return tl::unexpected(root.error());
  }
  model_.components[component].root = *root;
  addName(component, NameKind::id, "root", *root);
  if (auto walked = walkBody(BodyContext{.component = component,
                                         .element = *root,
                                         .topLevel = true,
                                         .state = isState},
                             declaration.node);
      !walked) {
    return walked;
  }
  model_.components[component].propertyCount =
      static_cast<std::uint32_t>(model_.properties.size()) -
      model_.components[component].firstProperty;
  model_.components[component].callableCount =
      static_cast<std::uint32_t>(model_.callables.size()) -
      model_.components[component].firstCallable;
  return {};
}

Result<void> Checker::walkBody(const BodyContext& context, const Cursor& node)
{
  auto children = ChildStream{node};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child) || !isMemberKind(nodeKindOf(child))) {
      continue;
    }
    if (auto walked = walkMember(context, child); !walked) {
      return walked;
    }
  }
  return {};
}

Result<void> Checker::walkMember(const BodyContext& context,
                                 const Cursor& member)
{
  const auto kind = nodeKindOf(member);
  if (kind == syntax::NodeKind::forBlock) {
    report(check_errors::UNSUPPORTED_CONSTRUCT, spanOf(member));
    return {};
  }
  if (!context.topLevel && (kind == syntax::NodeKind::propertyDecl ||
                            kind == syntax::NodeKind::callbackDecl ||
                            kind == syntax::NodeKind::actionDecl ||
                            kind == syntax::NodeKind::modelDecl)) {
    misplaced(member);
    return {};
  }
  if (kind == syntax::NodeKind::propertyDecl) {
    return declareProperty(context, member);
  }
  if (context.state) {
    if (kind == syntax::NodeKind::actionDecl) {
      return declareCallable(context, member, true);
    }
    if (kind == syntax::NodeKind::modelDecl) {
      return declareModel(context, member);
    }
    misplaced(member);
    return {};
  }
  switch (kind) {
    case syntax::NodeKind::callbackDecl:
      return declareCallable(context, member, false);
    case syntax::NodeKind::actionDecl:
      misplaced(member);
      return {};
    case syntax::NodeKind::modelDecl:
      return declareModel(context, member);
    case syntax::NodeKind::idAssignment:
      return declareId(context, member);
    case syntax::NodeKind::propertyAssignment:
      addPending(PendingKind::assignment, context.element, NO_INDEX, NO_INDEX,
                 member);
      return {};
    case syntax::NodeKind::twoWayBinding:
      addPending(PendingKind::twoWay, context.element, NO_INDEX, NO_INDEX,
                 member);
      return {};
    case syntax::NodeKind::animateMember:
      addPending(PendingKind::animation, context.element, NO_INDEX, NO_INDEX,
                 member);
      return {};
    case syntax::NodeKind::whenBlock:
      return walkWhen(context, member);
    case syntax::NodeKind::componentInstance:
      return createInstance(context, member);
    default:
      return {};
  }
}

Result<void> Checker::declareProperty(const BodyContext& context,
                                      const Cursor& member)
{
  auto qualifier = Qualifier::none;
  auto declaredName = std::optional<Cursor>{};
  auto typeName = std::optional<Cursor>{};
  auto initializer = std::optional<Cursor>{};
  auto afterProperty = false;
  auto afterColon = false;
  auto afterEqual = false;
  auto children = ChildStream{member};
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child)) {
      if (afterEqual && !initializer && isExpressionKind(nodeKindOf(child))) {
        initializer = child;
      }
      continue;
    }
    switch (tokenKindOf(child)) {
      case syntax::TokenKind::keywordIn:
        qualifier = afterProperty ? qualifier : Qualifier::in;
        break;
      case syntax::TokenKind::keywordOut:
        qualifier = afterProperty ? qualifier : Qualifier::out;
        break;
      case syntax::TokenKind::keywordInout:
        qualifier = afterProperty ? qualifier : Qualifier::inout;
        break;
      case syntax::TokenKind::keywordPrivate:
        qualifier = afterProperty ? qualifier : Qualifier::privateProperty;
        break;
      case syntax::TokenKind::keywordProperty:
        afterProperty = true;
        break;
      case syntax::TokenKind::colon:
        afterColon = true;
        break;
      case syntax::TokenKind::equal:
        afterEqual = true;
        break;
      case syntax::TokenKind::identifier:
        if (afterProperty && !afterColon && !declaredName) {
          declaredName = child;
        }
        else if (afterColon && !afterEqual && !typeName) {
          typeName = child;
        }
        break;
      default:
        break;
    }
  }
  if (!declaredName) {
    return {};
  }
  const auto name = spanOf(*declaredName);
  const auto text = tokenTextOf(*declaredName);
  if (declaredNameTaken(context.component, text)) {
    report(check_errors::DUPLICATE_DECLARATION, name);
    return {};
  }
  const auto type = typeName ? resolveType(*typeName) : Type{};
  const auto index = static_cast<std::uint32_t>(model_.properties.size());
  model_.properties.push_back(PropertyInfo{.name = name,
                                           .span = spanOf(member),
                                           .component = context.component,
                                           .qualifier = qualifier,
                                           .type = type});
  addName(context.component, NameKind::property, text, index);
  if (initializer) {
    const auto local =
        itemBase(context.state) +
        (index - model_.components[context.component].firstProperty);
    addPending(PendingKind::initializer, context.element, index, local, member);
  }
  return {};
}

Result<void> Checker::declareCallable(const BodyContext& context,
                                      const Cursor& member, bool action)
{
  const auto name = firstIdentifier(member);
  if (!name) {
    return {};
  }
  const auto text = tokenTextOf(*name);
  if (declaredNameTaken(context.component, text)) {
    report(check_errors::DUPLICATE_DECLARATION, spanOf(*name));
    return {};
  }
  const auto index = static_cast<std::uint32_t>(model_.callables.size());
  const auto firstParameter =
      static_cast<std::uint32_t>(model_.parameters.size());
  parameterNames_.clear();
  auto children = ChildStream{member};
  while (!children.done()) {
    const auto child = children.next();
    if (!isNode(child) || nodeKindOf(child) != syntax::NodeKind::parameter) {
      continue;
    }
    const auto parameterName = firstIdentifier(child);
    const auto parameterSpan =
        parameterName ? spanOf(*parameterName) : spanOf(child);
    if (parameterName) {
      const auto parameterText = tokenTextOf(*parameterName);
      if (std::ranges::find(parameterNames_, parameterText) !=
          parameterNames_.end()) {
        report(check_errors::DUPLICATE_DECLARATION, parameterSpan);
      }
      parameterNames_.push_back(parameterText);
    }
    const auto typeName = identifierAfterToken(child, syntax::TokenKind::colon);
    model_.parameters.push_back(
        ParameterInfo{.name = parameterSpan,
                      .span = spanOf(child),
                      .type = typeName ? resolveType(*typeName) : Type{}});
  }
  model_.callables.push_back(
      CallableInfo{.name = spanOf(*name),
                   .span = spanOf(member),
                   .component = context.component,
                   .action = action,
                   .firstParameter = firstParameter,
                   .parameterCount =
                       static_cast<std::uint32_t>(model_.parameters.size()) -
                       firstParameter});
  addName(context.component, NameKind::callable, text, index);
  return {};
}

Result<void> Checker::declareModel(const BodyContext& context,
                                   const Cursor& member)
{
  const auto name = firstIdentifier(member);
  if (!name) {
    return {};
  }
  const auto text = tokenTextOf(*name);
  if (declaredNameTaken(context.component, text)) {
    report(check_errors::DUPLICATE_DECLARATION, spanOf(*name));
    return {};
  }
  const auto index = static_cast<std::uint32_t>(model_.models.size());
  model_.models.push_back(ModelInfo{.name = spanOf(*name),
                                    .span = spanOf(member),
                                    .component = context.component});
  addName(context.component, NameKind::model, text, index);
  return {};
}

Result<void> Checker::declareId(const BodyContext& context,
                                const Cursor& member)
{
  const auto name = identifierAfterToken(member, syntax::TokenKind::colon);
  if (!name) {
    return {};
  }
  const auto span = spanOf(*name);
  const auto text = tokenTextOf(*name);
  if (model_.elements[context.element].id.length != 0 ||
      names_.contains(NameKey{.scope = context.component,
                              .kind = NameKind::id,
                              .name = text})) {
    report(check_errors::DUPLICATE_ID, span);
    return {};
  }
  addName(context.component, NameKind::id, text, context.element);
  model_.elements[context.element].id = span;
  return {};
}

Result<void> Checker::createInstance(const BodyContext& context,
                                     const Cursor& member)
{
  const auto name = firstIdentifier(member);
  if (!name) {
    return {};
  }
  const auto type = resolveElementType(*name);
  const auto created = newElement(ElementInfo{.span = spanOf(member),
                                              .typeName = spanOf(*name),
                                              .type = type,
                                              .component = context.component,
                                              .parent = context.element});
  if (!created) {
    return tl::unexpected(created.error());
  }
  return walkBody(BodyContext{.component = context.component,
                              .element = *created,
                              .topLevel = false,
                              .state = false},
                  member);
}

Result<void> Checker::walkWhen(const BodyContext& context, const Cursor& member)
{
  addPending(PendingKind::condition, context.element, NO_INDEX, NO_INDEX,
             member);
  conditionStack_.push_back(static_cast<std::uint32_t>(pending_.size() - 1));
  auto walked = walkBody(BodyContext{.component = context.component,
                                     .element = context.element,
                                     .topLevel = false,
                                     .state = false},
                         member);
  conditionStack_.pop_back();
  return walked;
}

Result<std::uint32_t> Checker::newElement(ElementInfo element)
{
  if (model_.elements.size() >= MAX_CHECK_ELEMENTS) {
    return fail(check_errors::TOO_MANY_ELEMENTS,
                "more than " + std::to_string(MAX_CHECK_ELEMENTS) +
                    " elements");
  }
  model_.elements.push_back(element);
  return static_cast<std::uint32_t>(model_.elements.size() - 1);
}

void Checker::addPending(PendingKind kind, std::uint32_t element,
                         std::uint32_t property, std::uint32_t local,
                         const Cursor& member)
{
  const auto chainBegin = static_cast<std::uint32_t>(chainItems_.size());
  chainItems_.insert(chainItems_.end(), conditionStack_.begin(),
                     conditionStack_.end());
  pending_.push_back(Pending{.kind = kind,
                             .element = element,
                             .property = property,
                             .local = local,
                             .member = member,
                             .chainBegin = chainBegin,
                             .chainCount = static_cast<std::uint32_t>(
                                 conditionStack_.size())});
}

void Checker::misplaced(const Cursor& member)
{
  report(check_errors::MISPLACED_MEMBER, spanOf(member));
}

bool Checker::declaredNameTaken(std::uint32_t component, std::string_view name)
{
  if (names_.contains(NameKey{.scope = component,
                              .kind = NameKind::property,
                              .name = name}) ||
      names_.contains(NameKey{.scope = component,
                              .kind = NameKind::callable,
                              .name = name}) ||
      names_.contains(
          NameKey{.scope = component, .kind = NameKind::model, .name = name})) {
    return true;
  }
  if (model_.components[component].kind == ComponentKind::state) {
    return false;
  }
  for (const auto& property :
       catalog::catalogElements()[catalog::ITEM_ELEMENT].properties) {
    if (property.name == name) {
      return true;
    }
  }
  return false;
}

void Checker::addName(std::uint32_t component, NameKind kind,
                      std::string_view name, std::uint32_t index)
{
  names_.emplace(NameKey{.scope = component, .kind = kind, .name = name},
                 index);
}

Type Checker::resolveType(const Cursor& name)
{
  const auto text = tokenTextOf(name);
  for (const auto& [builtin, kind] : BUILTIN_TYPES) {
    if (builtin == text) {
      return Type{.kind = kind, .index = NO_INDEX};
    }
  }
  if (const auto found = fileNames_.find(text); found != fileNames_.end()) {
    if (found->second.kind == FileNameKind::component) {
      return Type{.kind = TypeKind::component, .index = found->second.index};
    }
    if (found->second.kind == FileNameKind::importName) {
      return Type{.kind = TypeKind::opaque, .index = found->second.index};
    }
  }
  report(check_errors::UNKNOWN_TYPE, spanOf(name));
  return Type{};
}

ElementType Checker::resolveElementType(const Cursor& name)
{
  const auto text = tokenTextOf(name);
  if (const auto found = fileNames_.find(text); found != fileNames_.end()) {
    if (found->second.kind == FileNameKind::importName) {
      return ElementType{.kind = ElementKind::opaque,
                         .index = found->second.index};
    }
    if (found->second.kind == FileNameKind::component) {
      return ElementType{.kind = ElementKind::component,
                         .index = found->second.index};
    }
  }
  const auto catalogIndex = catalog::findCatalogElement(text);
  if (catalogIndex != catalog::NOT_FOUND) {
    return ElementType{.kind = ElementKind::catalog, .index = catalogIndex};
  }
  report(check_errors::UNKNOWN_ELEMENT_TYPE, spanOf(name));
  return ElementType{};
}

Result<void> Checker::assignSlots()
{
  auto total = std::uint32_t{0};
  for (auto& element : model_.elements) {
    const auto count = slotCountOf(element);
    if (count > MAX_CHECK_SLOTS - total) {
      return fail(check_errors::TOO_MANY_SLOTS,
                  "more than " + std::to_string(MAX_CHECK_SLOTS) +
                      " element properties");
    }
    element.firstSlot = total;
    element.slotCount = count;
    total += count;
  }
  model_.storage.resize(total);
  std::iota(model_.storage.begin(), model_.storage.end(), 0U);
  return {};
}

std::uint32_t Checker::slotCountOf(const ElementInfo& element) const
{
  switch (element.type.kind) {
    case ElementKind::catalog:
      return static_cast<std::uint32_t>(
          catalog::catalogElements()[element.type.index].properties.size());
    case ElementKind::component: {
      const auto& component = model_.components[element.type.index];
      return itemBase(component.kind == ComponentKind::state) +
             component.propertyCount;
    }
    default:
      return 0;
  }
}
}
