#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/check/checker.hxx"
#include "compiler/check/element-catalog.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/check/type-rules.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <vector>

namespace nacar::check
{
namespace
{
void sortUnique(std::vector<Dependency>& reads)
{
  std::sort(reads.begin(), reads.end(),
            [](const Dependency& left, const Dependency& right) {
              return left.element != right.element
                         ? left.element < right.element
                         : left.property < right.property;
            });
  reads.erase(std::unique(reads.begin(), reads.end()), reads.end());
}
}

Result<void> Checker::typePending()
{
  for (auto index = std::size_t{0}; index < pending_.size(); ++index) {
    auto typed = Result<void>{};
    switch (pending_[index].kind) {
      case PendingKind::condition:
        typed = typeCondition(index);
        break;
      case PendingKind::assignment:
        typed = typeAssignment(index);
        break;
      case PendingKind::initializer:
        typed = typeInitializer(index);
        break;
      case PendingKind::twoWay:
        typed = typeTwoWay(index);
        break;
      case PendingKind::animation:
        typed = typeAnimation(index);
        break;
    }
    if (!typed) {
      return typed;
    }
  }
  return {};
}

Result<void> Checker::typeCondition(std::size_t index)
{
  const auto pending = pending_[index];
  reads_.clear();
  if (const auto expression = firstExpression(pending.member)) {
    const auto type = typeOf(scopeOf(pending.element), *expression);
    if (!isBoolish(type)) {
      report(check_errors::TYPE_MISMATCH, spanOf(*expression));
    }
  }
  sortUnique(reads_);
  pending_[index].readBegin =
      static_cast<std::uint32_t>(conditionReads_.size());
  pending_[index].readCount = static_cast<std::uint32_t>(reads_.size());
  conditionReads_.insert(conditionReads_.end(), reads_.begin(), reads_.end());
  return {};
}

Result<void> Checker::typeAssignment(std::size_t index)
{
  const auto pending = pending_[index];
  const auto name = firstIdentifier(pending.member);
  if (!name) {
    return {};
  }
  const auto expression = firstExpression(pending.member);
  const auto scope = scopeOf(pending.element);
  reads_.clear();
  const auto text = tokenTextOf(*name);
  if (isHandlerName(text)) {
    return typeHandler(pending, *name, expression, scope);
  }
  if (isOpaque(pending.element)) {
    if (expression) {
      typeOf(scope, *expression);
    }
    return recordBinding(BindingKind::assignment, pending.element,
                         OPAQUE_PROPERTY, pending.member, expression, pending);
  }
  const auto nameSpan = spanOf(*name);
  const auto property = findProperty(pending.element, text);
  if (!property) {
    report(check_errors::UNKNOWN_PROPERTY, nameSpan);
    if (expression) {
      typeOf(scope, *expression);
    }
    return {};
  }
  writable(pending.element, *property, nameSpan);
  if (expression && !assignable(typeOf(scope, *expression), property->type)) {
    report(check_errors::TYPE_MISMATCH, spanOf(*expression));
  }
  bindEvents_.push_back(
      BindEvent{.slot = slotOf(pending.element, property->local),
                .span = nameSpan});
  return recordBinding(BindingKind::assignment, pending.element,
                       property->local, pending.member, expression, pending);
}

Result<void> Checker::typeInitializer(std::size_t index)
{
  const auto pending = pending_[index];
  const auto expression = firstExpression(pending.member);
  reads_.clear();
  if (expression) {
    const auto type = typeOf(scopeOf(pending.element), *expression);
    if (!assignable(type, model_.properties[pending.property].type)) {
      report(check_errors::TYPE_MISMATCH, spanOf(*expression));
    }
  }
  return recordBinding(BindingKind::initializer, pending.element, pending.local,
                       pending.member, expression, pending);
}

Result<void> Checker::typeTwoWay(std::size_t index)
{
  const auto pending = pending_[index];
  const auto scope = scopeOf(pending.element);
  const auto target = firstIdentifier(pending.member);
  auto children = ChildStream{pending.member};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child) &&
        tokenKindOf(child) == syntax::TokenKind::lessEqualGreater) {
      break;
    }
  }
  reads_.clear();
  const auto path = resolvePath(scope, children);
  const auto memberSpan = spanOf(pending.member);

  auto targetLocal = OPAQUE_PROPERTY;
  auto targetType = Type{};
  if (target && !isOpaque(pending.element)) {
    const auto nameSpan = spanOf(*target);
    if (const auto property =
            findProperty(pending.element, tokenTextOf(*target))) {
      writable(pending.element, *property, nameSpan);
      targetLocal = property->local;
      targetType = property->type;
      bindEvents_.push_back(
          BindEvent{.slot = slotOf(pending.element, targetLocal),
                    .span = nameSpan});
    }
    else {
      report(check_errors::UNKNOWN_PROPERTY, nameSpan);
    }
  }

  auto pathElement = NO_INDEX;
  auto pathLocal = OPAQUE_PROPERTY;
  auto pathType = Type{};
  switch (path.kind) {
    case ResolvedKind::property:
      writable(path.element,
               PropertyRef{.local = path.local,
                           .type = path.type,
                           .builtin = path.builtin,
                           .qualifier = path.qualifier},
               memberSpan);
      pathElement = path.element;
      pathLocal = path.local;
      pathType = path.type;
      break;
    case ResolvedKind::opaqueMember:
      pathElement = path.element;
      break;
    case ResolvedKind::element:
    case ResolvedKind::componentValue:
      report(check_errors::NOT_A_VALUE, memberSpan);
      break;
    case ResolvedKind::importedValue:
    case ResolvedKind::none:
      break;
  }

  if (!isUnknown(targetType) && !isUnknown(pathType) &&
      targetType != pathType) {
    report(check_errors::TWO_WAY_TYPE_MISMATCH, memberSpan);
  }
  model_.aliases.push_back(AliasInfo{.span = memberSpan,
                                     .element = pending.element,
                                     .property = targetLocal,
                                     .pathElement = pathElement,
                                     .pathProperty = pathLocal});
  return {};
}

Result<void> Checker::typeAnimation(std::size_t index)
{
  const auto pending = pending_[index];
  const auto name = firstIdentifier(pending.member);
  if (name && !isOpaque(pending.element) &&
      !findProperty(pending.element, tokenTextOf(*name))) {
    report(check_errors::UNKNOWN_PROPERTY, spanOf(*name));
  }
  reads_.clear();
  if (const auto expression = firstExpression(pending.member)) {
    const auto type = typeOf(scopeOf(pending.element), *expression);
    if (!assignable(type, Type{.kind = TypeKind::duration})) {
      report(check_errors::TYPE_MISMATCH, spanOf(*expression));
    }
  }
  return {};
}

Result<void> Checker::typeHandler(const Pending& pending, const Cursor& name,
                                  const std::optional<Cursor>& expression,
                                  Scope scope)
{
  const auto signalName = handlerSignalName(tokenTextOf(name));
  const auto nameSpan = spanOf(name);
  const auto element = pending.element;
  const auto& info = model_.elements[element];
  auto signal = NO_INDEX;
  if (isOpaque(element)) {
    signal = OPAQUE_PROPERTY;
  }
  else if (info.type.kind == ElementKind::catalog) {
    const auto signals = catalogElements()[info.type.index].signals;
    for (auto candidate = std::size_t{0}; candidate < signals.size();
         ++candidate) {
      if (signals[candidate] == signalName) {
        signal = static_cast<std::uint32_t>(candidate);
      }
    }
  }
  else {
    const auto found = names_.find(NameKey{.scope = info.type.index,
                                           .kind = NameKind::callable,
                                           .name = signalName});
    if (found != names_.end() && !model_.callables[found->second].action) {
      signal = found->second;
    }
  }
  if (signal == NO_INDEX) {
    report(check_errors::UNKNOWN_SIGNAL, nameSpan);
  }
  else if (signal != OPAQUE_PROPERTY &&
           !handlerKeys_
                .insert((static_cast<std::uint64_t>(element) << 32U) | signal)
                .second) {
    report(check_errors::DUPLICATE_BINDING, nameSpan);
  }
  reads_.clear();
  if (!expression) {
    return {};
  }
  if (nodeKindOf(*expression) != syntax::NodeKind::callExpr) {
    report(check_errors::NOT_CALLABLE, spanOf(*expression));
    return {};
  }
  typeOfCall(scope, *expression);
  if (signal == NO_INDEX) {
    return {};
  }
  return recordBinding(BindingKind::handler, element, signal, pending.member,
                       expression, pending);
}

Result<void> Checker::recordBinding(BindingKind kind, std::uint32_t element,
                                    std::uint32_t target, const Cursor& member,
                                    const std::optional<Cursor>& expression,
                                    const Pending& pending)
{
  if (!expression) {
    return {};
  }
  if (model_.bindings.size() >= MAX_CHECK_BINDINGS) {
    return fail(check_errors::TOO_MANY_BINDINGS,
                "more than " + std::to_string(MAX_CHECK_BINDINGS) +
                    " bindings");
  }
  for (auto item = std::uint32_t{0}; item < pending.chainCount; ++item) {
    const auto& condition = pending_[chainItems_[pending.chainBegin + item]];
    reads_.insert(reads_.end(), conditionReads_.begin() + condition.readBegin,
                  conditionReads_.begin() + condition.readBegin +
                      condition.readCount);
  }
  sortUnique(reads_);
  if (reads_.size() > MAX_CHECK_DEPENDENCIES - model_.dependencyList.size()) {
    return fail(check_errors::TOO_MANY_DEPENDENCIES,
                "more than " + std::to_string(MAX_CHECK_DEPENDENCIES) +
                    " dependencies");
  }
  const auto first = static_cast<std::uint32_t>(model_.dependencyList.size());
  model_.dependencyList.insert(model_.dependencyList.end(), reads_.begin(),
                               reads_.end());
  model_.bindings.push_back(
      BindingInfo{.kind = kind,
                  .span = spanOf(member),
                  .expression = spanOf(*expression),
                  .element = element,
                  .target = target,
                  .firstDependency = first,
                  .dependencyCount =
                      static_cast<std::uint32_t>(reads_.size())});
  return {};
}
}
