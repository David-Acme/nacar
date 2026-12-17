#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/check/checker.hxx"
#include "compiler/check/color-literal.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/check/number-literal.hxx"
#include "compiler/check/type-rules.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "runtime/catalog/element-catalog.hxx"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace nacar::check
{
namespace
{
template <typename Visit>
void forEachArgument(const Cursor& call, const Visit& visit)
{
  auto children = ChildStream{call};
  auto opened = false;
  auto index = std::uint32_t{0};
  auto current = std::optional<Cursor>{};
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child)) {
      if (opened && !current && isExpressionKind(nodeKindOf(child))) {
        current = child;
      }
      continue;
    }
    const auto kind = tokenKindOf(child);
    if (kind == syntax::TokenKind::leftParen && !opened) {
      opened = true;
    }
    else if ((kind == syntax::TokenKind::comma ||
              kind == syntax::TokenKind::rightParen) &&
             current) {
      visit(index, *current);
      ++index;
      current.reset();
    }
  }
  if (current) {
    visit(index, *current);
  }
}

std::optional<Cursor> calleeName(const Cursor& callee)
{
  auto children = ChildStream{callee};
  auto first = std::optional<Cursor>{};
  auto second = std::optional<Cursor>{};
  auto count = std::uint32_t{0};
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child) ||
        tokenKindOf(child) != syntax::TokenKind::identifier) {
      continue;
    }
    if (!first) {
      first = child;
    }
    else if (!second) {
      second = child;
    }
    ++count;
  }
  if (count == 1) {
    return first;
  }
  if (count == 2 && first && tokenTextOf(*first) == "root") {
    return second;
  }
  return std::nullopt;
}
}

Scope Checker::scopeOf(std::uint32_t element) const
{
  const auto component = model_.elements[element].component;
  return Scope{.component = component,
               .element = element,
               .state =
                   model_.components[component].kind == ComponentKind::state};
}

bool Checker::isOpaque(std::uint32_t element) const
{
  const auto kind = model_.elements[element].type.kind;
  return kind == ElementKind::opaque || kind == ElementKind::unknown;
}

std::optional<PropertyRef> Checker::findProperty(std::uint32_t element,
                                                 std::string_view name) const
{
  const auto& info = model_.elements[element];
  if (info.type.kind == ElementKind::catalog) {
    const auto& properties =
        catalog::catalogElements()[info.type.index].properties;
    for (auto index = std::size_t{0}; index < properties.size(); ++index) {
      if (properties[index].name == name) {
        return PropertyRef{.local = static_cast<std::uint32_t>(index),
                           .type =
                               Type{.kind = typeKindOf(properties[index].type)},
                           .builtin = true,
                           .qualifier = Qualifier::none};
      }
    }
    return std::nullopt;
  }
  if (info.type.kind != ElementKind::component) {
    return std::nullopt;
  }
  const auto component = info.type.index;
  const auto isState =
      model_.components[component].kind == ComponentKind::state;
  if (!isState) {
    const auto& items =
        catalog::catalogElements()[catalog::ITEM_ELEMENT].properties;
    for (auto index = std::size_t{0}; index < items.size(); ++index) {
      if (items[index].name == name) {
        return PropertyRef{.local = static_cast<std::uint32_t>(index),
                           .type = Type{.kind = typeKindOf(items[index].type)},
                           .builtin = true,
                           .qualifier = Qualifier::none};
      }
    }
  }
  const auto found = names_.find(
      NameKey{.scope = component, .kind = NameKind::property, .name = name});
  if (found == names_.end()) {
    return std::nullopt;
  }
  const auto& declared = model_.properties[found->second];
  return PropertyRef{.local = itemBase(isState) + found->second -
                              model_.components[component].firstProperty,
                     .type = declared.type,
                     .builtin = false,
                     .qualifier = declared.qualifier};
}

Resolved Checker::resolveHead(const Scope& scope, const Cursor& token)
{
  const auto text = tokenTextOf(token);
  if (!scope.state) {
    if (const auto id = names_.find(NameKey{.scope = scope.component,
                                            .kind = NameKind::id,
                                            .name = text});
        id != names_.end()) {
      return Resolved{.kind = ResolvedKind::element, .element = id->second};
    }
  }
  if (isOpaque(scope.element)) {
    return Resolved{.kind = ResolvedKind::opaqueMember,
                    .element = scope.element};
  }
  if (const auto own = findProperty(scope.element, text)) {
    return Resolved{.kind = ResolvedKind::property,
                    .element = scope.element,
                    .local = own->local,
                    .type = own->type,
                    .builtin = own->builtin,
                    .qualifier = own->qualifier};
  }
  const auto root = model_.components[scope.component].root;
  if (root != scope.element) {
    if (const auto inherited = findProperty(root, text)) {
      return Resolved{.kind = ResolvedKind::property,
                      .element = root,
                      .local = inherited->local,
                      .type = inherited->type,
                      .builtin = inherited->builtin,
                      .qualifier = inherited->qualifier};
    }
  }
  if (const auto file = fileNames_.find(text); file != fileNames_.end()) {
    if (file->second.kind == FileNameKind::importName) {
      return Resolved{.kind = ResolvedKind::importedValue};
    }
    return Resolved{.kind = ResolvedKind::componentValue};
  }
  report(check_errors::UNKNOWN_NAME, spanOf(token));
  return Resolved{};
}

Resolved Checker::resolveMember(const Resolved& current, const Cursor& token)
{
  switch (current.kind) {
    case ResolvedKind::element: {
      if (isOpaque(current.element)) {
        return Resolved{.kind = ResolvedKind::opaqueMember,
                        .element = current.element};
      }
      const auto found = findProperty(current.element, tokenTextOf(token));
      if (!found) {
        report(check_errors::UNKNOWN_PROPERTY, spanOf(token));
        return Resolved{};
      }
      return Resolved{.kind = ResolvedKind::property,
                      .element = current.element,
                      .local = found->local,
                      .type = found->type,
                      .builtin = found->builtin,
                      .qualifier = found->qualifier};
    }
    case ResolvedKind::property:
      report(check_errors::UNKNOWN_PROPERTY, spanOf(token));
      return Resolved{};
    case ResolvedKind::opaqueMember:
    case ResolvedKind::importedValue:
    case ResolvedKind::componentValue:
      return current;
    case ResolvedKind::none:
      return Resolved{};
  }
  return Resolved{};
}

Resolved Checker::resolvePath(const Scope& scope, ChildStream& children)
{
  auto current = Resolved{};
  auto first = true;
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child) ||
        tokenKindOf(child) != syntax::TokenKind::identifier) {
      continue;
    }
    current = first ? resolveHead(scope, child) : resolveMember(current, child);
    first = false;
  }
  return current;
}

bool Checker::readable(const Resolved& resolved, Span span)
{
  if (resolved.builtin || model_.elements[resolved.element].root) {
    return true;
  }
  if (resolved.qualifier == Qualifier::none ||
      resolved.qualifier == Qualifier::privateProperty) {
    report(check_errors::NOT_ACCESSIBLE, span);
    return false;
  }
  return true;
}

bool Checker::writable(std::uint32_t element, const PropertyRef& property,
                       Span span)
{
  if (property.builtin) {
    return true;
  }
  if (model_.elements[element].root) {
    if (property.qualifier == Qualifier::in) {
      report(check_errors::WRITE_IN_PROPERTY, span);
      return false;
    }
    return true;
  }
  if (property.qualifier == Qualifier::none ||
      property.qualifier == Qualifier::privateProperty) {
    report(check_errors::NOT_ACCESSIBLE, span);
    return false;
  }
  if (property.qualifier == Qualifier::out) {
    report(check_errors::WRITE_OUT_PROPERTY, span);
    return false;
  }
  return true;
}

Type Checker::typeOf(const Scope& scope, const Cursor& expression)
{
  switch (nodeKindOf(expression)) {
    case syntax::NodeKind::literal:
      return typeOfLiteral(expression);
    case syntax::NodeKind::nameExpr:
    case syntax::NodeKind::memberExpr:
      return typeOfPathNode(scope, expression);
    case syntax::NodeKind::callExpr:
      report(check_errors::NOT_CALLABLE, spanOf(expression));
      return Type{};
    case syntax::NodeKind::unaryExpr:
      return typeOfUnary(scope, expression);
    case syntax::NodeKind::binaryExpr:
      return typeOfBinary(scope, expression);
    case syntax::NodeKind::parenExpr:
      if (const auto inner = firstExpression(expression)) {
        return typeOf(scope, *inner);
      }
      return Type{};
    case syntax::NodeKind::conditionalExpr:
      return typeOfConditional(scope, expression);
    default:
      return Type{};
  }
}

Type Checker::typeOfLiteral(const Cursor& literal)
{
  auto children = ChildStream{literal};
  if (children.done()) {
    return Type{};
  }
  const auto token = children.next();
  if (!isToken(token)) {
    return Type{};
  }
  switch (tokenKindOf(token)) {
    case syntax::TokenKind::keywordTrue:
    case syntax::TokenKind::keywordFalse:
      return Type{.kind = TypeKind::boolean};
    case syntax::TokenKind::string:
      return Type{.kind = TypeKind::string};
    case syntax::TokenKind::colorLiteral: {
      const auto color = classifyColor(tokenTextOf(token));
      switch (color.cls) {
        case ColorClass::valid:
          return Type{.kind = TypeKind::color};
        case ColorClass::notHex:
          report(check_errors::COLOR_NOT_HEX, spanOf(token));
          return Type{};
        case ColorClass::digitCount:
          report(check_errors::COLOR_DIGIT_COUNT, spanOf(token));
          return Type{};
      }
      return Type{};
    }
    case syntax::TokenKind::integer:
    case syntax::TokenKind::decimal:
    case syntax::TokenKind::numberWithUnit:
      break;
    default:
      return Type{};
  }
  const auto text = tokenTextOf(token);
  const auto split =
      text.size() - static_cast<std::size_t>(tokenOf(token).unitLength());
  const auto number = classifyNumber(text.substr(0, split), text.substr(split));
  switch (number.cls) {
    case NumberClass::zero:
      return Type{.kind = TypeKind::zero};
    case NumberClass::length:
      return Type{.kind = TypeKind::length};
    case NumberClass::duration:
      return Type{.kind = TypeKind::duration};
    case NumberClass::missingUnit:
      report(check_errors::MISSING_UNIT, spanOf(token));
      return Type{};
    case NumberClass::unknownUnit:
      report(check_errors::UNKNOWN_UNIT, spanOf(token));
      return Type{};
    case NumberClass::notRepresentable:
      report(check_errors::NUMBER_NOT_REPRESENTABLE, spanOf(token));
      return Type{};
  }
  return Type{};
}

Type Checker::typeOfPathNode(const Scope& scope, const Cursor& node)
{
  auto children = ChildStream{node};
  const auto resolved = resolvePath(scope, children);
  switch (resolved.kind) {
    case ResolvedKind::property:
      readable(resolved, spanOf(node));
      reads_.push_back(
          Dependency{.element = resolved.element, .property = resolved.local});
      return resolved.type;
    case ResolvedKind::opaqueMember:
      reads_.push_back(
          Dependency{.element = resolved.element, .property = OPAQUE_PROPERTY});
      return Type{};
    case ResolvedKind::element:
    case ResolvedKind::componentValue:
      report(check_errors::NOT_A_VALUE, spanOf(node));
      return Type{};
    case ResolvedKind::importedValue:
    case ResolvedKind::none:
      return Type{};
  }
  return Type{};
}

Type Checker::typeOfCall(const Scope& scope, const Cursor& call)
{
  const auto callee = firstExpression(call);
  auto target = std::optional<Cursor>{};
  auto callable = NO_INDEX;
  if (callee) {
    target = calleeName(*callee);
  }
  if (target) {
    const auto found = names_.find(NameKey{.scope = scope.component,
                                           .kind = NameKind::callable,
                                           .name = tokenTextOf(*target)});
    if (found != names_.end() && !model_.callables[found->second].action) {
      callable = found->second;
    }
  }
  if (callee && callable == NO_INDEX) {
    report(check_errors::NOT_CALLABLE, spanOf(*callee));
  }
  auto count = std::uint32_t{0};
  forEachArgument(call, [&count](std::uint32_t, const Cursor&) { ++count; });
  const auto matches = callable != NO_INDEX &&
                       count == model_.callables[callable].parameterCount;
  if (callable != NO_INDEX &&
      count != model_.callables[callable].parameterCount) {
    report(check_errors::ARGUMENT_COUNT, spanOf(call));
  }
  forEachArgument(call, [&](std::uint32_t position, const Cursor& argument) {
    const auto type = typeOf(scope, argument);
    if (matches &&
        !assignable(type,
                    model_
                        .parameters[model_.callables[callable].firstParameter +
                                    position]
                        .type)) {
      report(check_errors::TYPE_MISMATCH, spanOf(argument));
    }
  });
  return Type{};
}

Type Checker::typeOfUnary(const Scope& scope, const Cursor& node)
{
  auto children = ChildStream{node};
  auto op = std::optional<syntax::TokenKind>{};
  auto operand = std::optional<Cursor>{};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child) && !op) {
      op = tokenKindOf(child);
    }
    else if (!isToken(child) && !operand &&
             isExpressionKind(nodeKindOf(child))) {
      operand = child;
    }
  }
  if (!op) {
    return Type{};
  }
  const auto type = operand ? typeOf(scope, *operand) : Type{};
  if (*op == syntax::TokenKind::bang) {
    if (!isBoolish(type)) {
      report(check_errors::TYPE_MISMATCH, spanOf(node));
      return Type{};
    }
    return Type{.kind = TypeKind::boolean};
  }
  if (isUnitOrZero(type)) {
    return type;
  }
  if (!isUnknown(type)) {
    report(check_errors::TYPE_MISMATCH, spanOf(node));
  }
  return Type{};
}

Type Checker::typeOfBinary(const Scope& scope, const Cursor& node)
{
  auto children = ChildStream{node};
  auto op = std::optional<syntax::TokenKind>{};
  auto left = std::optional<Cursor>{};
  auto right = std::optional<Cursor>{};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child)) {
      if (!op) {
        op = tokenKindOf(child);
      }
      continue;
    }
    if (!isExpressionKind(nodeKindOf(child))) {
      continue;
    }
    if (!op && !left) {
      left = child;
    }
    else if (op && !right) {
      right = child;
    }
  }
  if (!op) {
    return Type{};
  }
  const auto leftType = left ? typeOf(scope, *left) : Type{};
  const auto rightType = right ? typeOf(scope, *right) : Type{};
  return binaryResult(*op, leftType, rightType, spanOf(node));
}

Type Checker::typeOfConditional(const Scope& scope, const Cursor& node)
{
  auto conditionPart = std::optional<Cursor>{};
  auto thenPart = std::optional<Cursor>{};
  auto elsePart = std::optional<Cursor>{};
  auto* part = &conditionPart;
  auto children = ChildStream{node};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child)) {
      if (tokenKindOf(child) == syntax::TokenKind::question) {
        part = &thenPart;
      }
      else if (tokenKindOf(child) == syntax::TokenKind::colon) {
        part = &elsePart;
      }
      continue;
    }
    if (isExpressionKind(nodeKindOf(child)) && !*part) {
      *part = child;
    }
  }
  const auto conditionType =
      conditionPart ? typeOf(scope, *conditionPart) : Type{};
  const auto thenType = thenPart ? typeOf(scope, *thenPart) : Type{};
  const auto elseType = elsePart ? typeOf(scope, *elsePart) : Type{};
  if (conditionPart && !isBoolish(conditionType)) {
    report(check_errors::TYPE_MISMATCH, spanOf(*conditionPart));
  }
  if (isUnknown(thenType)) {
    return elseType;
  }
  if (isUnknown(elseType) || thenType == elseType) {
    return thenType;
  }
  if (thenType.kind == TypeKind::zero && isUnit(elseType)) {
    return elseType;
  }
  if (elseType.kind == TypeKind::zero && isUnit(thenType)) {
    return thenType;
  }
  report(check_errors::TYPE_MISMATCH, spanOf(node));
  return Type{};
}

Type Checker::additiveResult(Type left, Type right, Span span)
{
  if (isUnknown(left) || isUnknown(right)) {
    return Type{};
  }
  if (left.kind == TypeKind::zero && right.kind == TypeKind::zero) {
    return left;
  }
  if (isUnit(left) && (left == right || right.kind == TypeKind::zero)) {
    return left;
  }
  if (left.kind == TypeKind::zero && isUnit(right)) {
    return right;
  }
  if (isUnit(left) && isUnit(right)) {
    report(check_errors::MIXED_UNITS, span);
  }
  else {
    report(check_errors::TYPE_MISMATCH, span);
  }
  return Type{};
}

Type Checker::binaryResult(syntax::TokenKind op, Type left, Type right,
                           Span span)
{
  const auto eitherUnknown = isUnknown(left) || isUnknown(right);
  switch (op) {
    case syntax::TokenKind::ampAmp:
    case syntax::TokenKind::pipePipe:
      if (!isBoolish(left) || !isBoolish(right)) {
        report(check_errors::TYPE_MISMATCH, span);
        return Type{};
      }
      return Type{.kind = TypeKind::boolean};
    case syntax::TokenKind::equalEqual:
    case syntax::TokenKind::bangEqual:
      if (!eitherUnknown && left != right) {
        if (isUnit(left) && isUnit(right)) {
          report(check_errors::MIXED_UNITS, span);
          return Type{};
        }
        if (!isUnitOrZero(left) || !isUnitOrZero(right)) {
          report(check_errors::TYPE_MISMATCH, span);
          return Type{};
        }
      }
      return Type{.kind = TypeKind::boolean};
    case syntax::TokenKind::less:
    case syntax::TokenKind::lessEqual:
    case syntax::TokenKind::greater:
    case syntax::TokenKind::greaterEqual:
      if (eitherUnknown) {
        return Type{.kind = TypeKind::boolean};
      }
      if (isUnit(left) && isUnit(right) && left.kind != right.kind) {
        report(check_errors::MIXED_UNITS, span);
        return Type{};
      }
      if (!isUnitOrZero(left) || !isUnitOrZero(right)) {
        report(check_errors::TYPE_MISMATCH, span);
        return Type{};
      }
      return Type{.kind = TypeKind::boolean};
    case syntax::TokenKind::plus:
      if (left.kind == TypeKind::string && right.kind == TypeKind::string) {
        return Type{.kind = TypeKind::string};
      }
      return additiveResult(left, right, span);
    case syntax::TokenKind::minus:
      return additiveResult(left, right, span);
    case syntax::TokenKind::star:
      if (eitherUnknown) {
        return Type{};
      }
      if (left.kind == TypeKind::zero && right.kind == TypeKind::zero) {
        return left;
      }
      if (isUnit(left) && right.kind == TypeKind::zero) {
        return left;
      }
      if (left.kind == TypeKind::zero && isUnit(right)) {
        return right;
      }
      if (isUnit(left) && isUnit(right) && left.kind != right.kind) {
        report(check_errors::MIXED_UNITS, span);
      }
      else {
        report(check_errors::TYPE_MISMATCH, span);
      }
      return Type{};
    case syntax::TokenKind::slash:
      if (eitherUnknown) {
        return Type{};
      }
      if (left.kind == TypeKind::zero && right.kind == TypeKind::zero) {
        return left;
      }
      if (isUnit(left) && right.kind == TypeKind::zero) {
        return left;
      }
      if (isUnit(left) && isUnit(right) && left.kind != right.kind) {
        report(check_errors::MIXED_UNITS, span);
      }
      else {
        report(check_errors::TYPE_MISMATCH, span);
      }
      return Type{};
    default:
      return Type{};
  }
}
}
