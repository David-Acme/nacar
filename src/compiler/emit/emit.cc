#include "compiler/emit/emit.hxx"

#include "compiler/check/check.hxx"
#include "compiler/check/checker.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/emit/emit-errors.hxx"
#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/program.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <tuple>
#include <utility>
#include <vector>

namespace nacar::emit
{
namespace
{
constexpr auto INSTRUCTION_BYTES = std::uint32_t{8};

Result<void> inconsistent(std::string_view detail)
{
  return fail(emit_errors::INCONSISTENT_INPUT, std::string{detail});
}
}

Result<vm::Program> emitProgram(const syntax::ParseOutput& parsed,
                                const check::CheckOutput& checked)
{
  auto emitter = Emitter{parsed, checked};
  return emitter.run();
}

Emitter::Emitter(const syntax::ParseOutput& parsed,
                 const check::CheckOutput& checked)
    : parsed_{parsed}, checked_{checked}, model_{checked.model}
{
}

Result<vm::Program> Emitter::run()
{
  if (auto checked = checkInput(); !checked) {
    return tl::unexpected(checked.error());
  }
  buildTables();
  if (auto slots = buildSlotTypes(); !slots) {
    return tl::unexpected(slots.error());
  }
  if (auto writers = markWriters(); !writers) {
    return tl::unexpected(writers.error());
  }
  if (auto emitted = emitBindings(); !emitted) {
    return tl::unexpected(emitted.error());
  }
  if (auto built = buildElements(); !built) {
    return tl::unexpected(built.error());
  }
  if (auto limits = checkLimits(); !limits) {
    return tl::unexpected(limits.error());
  }
  return std::move(program_);
}

Result<void> Emitter::checkInput()
{
  if (!parsed_.diagnostics.empty()) {
    return fail(emit_errors::PARSE_ERRORS,
                std::to_string(parsed_.diagnostics.size()) +
                    " syntax diagnostics");
  }
  if (!checked_.diagnostics.empty()) {
    return fail(emit_errors::CHECKER_ERRORS,
                std::to_string(checked_.diagnostics.size()) +
                    " checker diagnostics");
  }
  source_ = parsed_.tree.root().text();
  return checkModel();
}

Result<void> Emitter::checkModel() const
{
  if (model_.bindings.size() > vm::MAX_BINDINGS) {
    return fail(emit_errors::TOO_LARGE, "more than bindings allowed");
  }
  const auto size = source_.size();
  const auto fits = [size](check::Span span) {
    return span.begin <= size && span.length <= size - span.begin;
  };
  const auto elements = model_.elements.size();
  const auto components = model_.components.size();
  const auto catalogElements = catalog::catalogElements();
  for (const auto& span : model_.imports) {
    if (!fits(span)) {
      return inconsistent("an import name is outside the source");
    }
  }
  for (const auto& info : model_.components) {
    if (!fits(info.name)) {
      return inconsistent("a component name is outside the source");
    }
    if (static_cast<std::uint64_t>(info.firstProperty) + info.propertyCount >
        model_.properties.size()) {
      return inconsistent("a component's properties are out of range");
    }
  }
  for (const auto& info : model_.properties) {
    if (!fits(info.name)) {
      return inconsistent("a property name is outside the source");
    }
  }
  auto slots = std::uint64_t{0};
  for (const auto& info : model_.elements) {
    if (info.component >= components) {
      return inconsistent("an element has no component");
    }
    if (info.id.length != 0 && !fits(info.id)) {
      return inconsistent("an element id is outside the source");
    }
    if (info.type.kind == check::ElementKind::catalog) {
      if (info.type.index >= catalogElements.size()) {
        return inconsistent("an element's catalog index is out of range");
      }
      if (static_cast<std::size_t>(info.slotCount) !=
          catalogElements[info.type.index].properties.size()) {
        return inconsistent("an element's slot count differs from its catalog "
                            "entry");
      }
    }
    if (info.type.kind == check::ElementKind::component) {
      if (info.type.index >= components) {
        return inconsistent("an element's component type is out of range");
      }
      const auto& declared = model_.components[info.type.index];
      if (info.slotCount !=
          check::itemBase(declared.kind == check::ComponentKind::state) +
              declared.propertyCount) {
        return inconsistent("an element's slot count differs from its "
                            "component");
      }
    }
    const auto root = model_.components[info.component].root;
    if (root >= elements || model_.elements[root].component != info.component ||
        model_.elements[root].type.kind != check::ElementKind::component ||
        model_.elements[root].type.index != info.component) {
      return inconsistent(
          "a component's root is not its own component element");
    }
    if (info.firstSlot != slots) {
      return inconsistent("an element's first slot does not follow the "
                          "previous element");
    }
    slots += info.slotCount;
    if (slots > vm::MAX_SLOTS) {
      return fail(emit_errors::TOO_LARGE, "more than slots allowed");
    }
  }
  if (model_.storage.size() != slots) {
    return inconsistent("the storage table does not cover every slot");
  }
  for (const auto group : model_.storage) {
    if (group >= slots) {
      return inconsistent("a storage group is outside the slots");
    }
  }
  auto dependencies = std::uint64_t{0};
  for (const auto& info : model_.bindings) {
    if (!fits(info.span)) {
      return inconsistent("a binding span is outside the source");
    }
    if (info.element >= elements) {
      return inconsistent("a binding has no element");
    }
    if (info.target != check::OPAQUE_PROPERTY &&
        info.target >= model_.elements[info.element].slotCount) {
      return inconsistent("a binding target is outside its element");
    }
    if (static_cast<std::uint64_t>(info.firstDependency) +
            info.dependencyCount >
        model_.dependencyList.size()) {
      return inconsistent("a binding's dependencies are out of range");
    }
    dependencies += info.dependencyCount;
    if (dependencies > vm::MAX_DEPENDENCIES) {
      return fail(emit_errors::TOO_LARGE, "more than dependencies allowed");
    }
  }
  for (const auto& dependency : model_.dependencyList) {
    if (dependency.element >= elements) {
      return inconsistent("a dependency has no element");
    }
    if (dependency.property != check::OPAQUE_PROPERTY &&
        dependency.property >= model_.elements[dependency.element].slotCount) {
      return inconsistent("a dependency property is outside its element");
    }
  }
  return {};
}

Result<void> Emitter::checkNesting(const check::Cursor& root) const
{
  auto pending = std::vector<std::pair<check::Cursor, std::size_t>>{};
  pending.emplace_back(root, std::size_t{1});
  while (!pending.empty()) {
    const auto [node, depth] = pending.back();
    pending.pop_back();
    if (depth > syntax::MAX_NESTING_DEPTH) {
      return fail(emit_errors::TOO_DEEP);
    }
    auto children = check::ChildStream{node};
    while (!children.done()) {
      if (const auto child = children.next(); check::isNode(child)) {
        pending.emplace_back(child, depth + 1);
      }
    }
  }
  return {};
}

void Emitter::buildTables()
{
  for (auto element = std::uint32_t{0}; element < model_.elements.size();
       ++element) {
    const auto& info = model_.elements[element];
    if (info.root) {
      idOwner_.emplace(std::pair{info.component, std::string_view{"root"}},
                       element);
    }
    if (info.id.length != 0) {
      idOwner_.emplace(std::pair{info.component, nameText(info.id)}, element);
    }
  }
  for (auto component = std::uint32_t{0}; component < model_.components.size();
       ++component) {
    const auto& info = model_.components[component];
    for (auto index = info.firstProperty;
         index < info.firstProperty + info.propertyCount; ++index) {
      propertyOwner_.emplace(std::pair{component,
                                       nameText(model_.properties[index].name)},
                             index);
    }
  }
  bindingAt_.reserve(model_.bindings.size());
  for (auto binding = std::uint32_t{0}; binding < model_.bindings.size();
       ++binding) {
    bindingAt_.emplace(model_.bindings[binding].span.begin, binding);
  }
  members_.assign(model_.bindings.size(), std::nullopt);
  conditions_.assign(model_.bindings.size(), {});
  indexMembers(
      check::Cursor{.element = parsed_.tree.root().green(), .offset = 0});
}

void Emitter::indexMembers(const check::Cursor& root)
{
  auto frames = std::vector<std::pair<check::ChildStream, bool>>{};
  frames.emplace_back(check::ChildStream{root}, false);
  while (!frames.empty()) {
    auto& [children, opened] = frames.back();
    if (children.done()) {
      if (opened) {
        conditionStack_.pop_back();
      }
      frames.pop_back();
      continue;
    }
    const auto child = children.next();
    if (!check::isNode(child)) {
      continue;
    }
    const auto kind = check::nodeKindOf(child);
    if (check::isMemberKind(kind)) {
      const auto found = bindingAt_.find(check::spanOf(child).begin);
      if (found != bindingAt_.end()) {
        members_[found->second] = child;
        conditions_[found->second] = conditionStack_;
      }
    }
    auto condition = false;
    if (kind == syntax::NodeKind::whenBlock) {
      if (const auto expression = check::firstExpression(child)) {
        conditionStack_.push_back(*expression);
        condition = true;
      }
    }
    frames.emplace_back(check::ChildStream{child}, condition);
  }
}

Result<void> Emitter::buildSlotTypes()
{
  slotTypes_.clear();
  for (auto element = std::uint32_t{0}; element < model_.elements.size();
       ++element) {
    const auto slots = model_.elements[element].slotCount;
    for (auto local = std::uint32_t{0}; local < slots; ++local) {
      const auto type = propertyType(element, local);
      if (!type) {
        return fail(emit_errors::UNSUPPORTED_TYPE,
                    "slot of element " + std::to_string(element));
      }
      auto valueType = valueTypeOf(*type, vm::ValueType::length);
      if (!valueType) {
        return tl::unexpected(valueType.error());
      }
      slotTypes_.push_back(*valueType);
    }
  }
  program_.slotTypes = slotTypes_;
  program_.groups = model_.storage;
  return {};
}

Result<void> Emitter::markWriters()
{
  const auto slots = slotTypes_.size();
  hasAssignment_.assign(slots, false);
  for (const auto& binding : model_.bindings) {
    if (binding.kind == check::BindingKind::assignment &&
        binding.target != check::OPAQUE_PROPERTY) {
      const auto slot =
          model_.elements[binding.element].firstSlot + binding.target;
      hasAssignment_[model_.storage[slot]] = true;
    }
  }
  auto initializers = std::vector<std::uint32_t>(slots, 0);
  for (const auto& binding : model_.bindings) {
    if (binding.kind != check::BindingKind::initializer ||
        binding.target == check::OPAQUE_PROPERTY) {
      continue;
    }
    const auto slot =
        model_.elements[binding.element].firstSlot + binding.target;
    const auto group = model_.storage[slot];
    if (!hasAssignment_[group] && ++initializers[group] > 1) {
      return fail(emit_errors::DUPLICATE_WRITER,
                  "storage group " + std::to_string(group));
    }
  }
  return {};
}

Result<void> Emitter::emitBindings()
{
  for (auto binding = std::uint32_t{0}; binding < model_.bindings.size();
       ++binding) {
    const auto& info = model_.bindings[binding];
    if (info.kind == check::BindingKind::handler) {
      return fail(emit_errors::HANDLER_NOT_BUILT, detailOf(info.span));
    }
    if (info.target == check::OPAQUE_PROPERTY) {
      return fail(emit_errors::OPAQUE_WRITE, detailOf(info.span));
    }
    const auto slot = model_.elements[info.element].firstSlot + info.target;
    if (info.kind == check::BindingKind::initializer &&
        hasAssignment_[model_.storage[slot]]) {
      continue;
    }
    if (auto emitted = emitBinding(binding); !emitted) {
      return emitted;
    }
  }
  return {};
}

Result<void> Emitter::emitBinding(std::uint32_t binding)
{
  const auto& info = model_.bindings[binding];
  const auto slot = model_.elements[info.element].firstSlot + info.target;
  const auto group = model_.storage[slot];
  const auto target = slotTypes_[group];
  const auto& member = members_[binding];
  if (!member) {
    return fail(emit_errors::INCONSISTENT_INPUT, detailOf(info.span));
  }
  const auto expression = check::firstExpression(*member);
  if (!expression) {
    return fail(emit_errors::INCONSISTENT_INPUT, detailOf(info.span));
  }
  if (auto nested = checkNesting(*expression); !nested) {
    return tl::unexpected(nested.error());
  }
  for (const auto& condition : conditions_[binding]) {
    if (auto nested = checkNesting(condition); !nested) {
      return tl::unexpected(nested.error());
    }
  }
  const auto begin = static_cast<std::uint32_t>(program_.code.size());
  depth_ = 0;
  maxDepth_ = 0;
  const auto& conditions = conditions_[binding];
  if (conditions.empty()) {
    auto emitted = emitExpression(info.element, *expression, target);
    if (!emitted) {
      return tl::unexpected(emitted.error());
    }
    if (*emitted != target) {
      return fail(emit_errors::TYPE_MISMATCH, detailOf(info.span));
    }
  }
  else {
    for (auto item = std::size_t{0}; item < conditions.size(); ++item) {
      auto condition = emitExpression(info.element, conditions[item],
                                      vm::ValueType::boolean);
      if (!condition) {
        return tl::unexpected(condition.error());
      }
      if (item > 0) {
        push(vm::Opcode::logicalAnd, vm::ValueType::boolean, 0, -1);
      }
    }
    push(vm::Opcode::jumpIfFalse, vm::ValueType::boolean, 0, -1);
    const auto toElse = here() - 1;
    const auto base = depth_;
    auto emitted = emitExpression(info.element, *expression, target);
    if (!emitted) {
      return tl::unexpected(emitted.error());
    }
    if (*emitted != target) {
      return fail(emit_errors::TYPE_MISMATCH, detailOf(info.span));
    }
    push(vm::Opcode::jump, vm::ValueType::boolean, 0, 0);
    const auto toEnd = here() - 1;
    patch(toElse, here());
    depth_ = base;
    emitDefault(target);
    patch(toEnd, here());
  }
  if (std::cmp_greater(maxDepth_, vm::MAX_STACK_DEPTH)) {
    return fail(emit_errors::STACK_TOO_DEEP, detailOf(info.span));
  }
  const auto dependencies = model_.dependenciesOf(binding);
  const auto dependencyBegin =
      static_cast<std::uint32_t>(program_.dependencies.size());
  for (const auto& dependency : dependencies) {
    if (dependency.property == check::OPAQUE_PROPERTY) {
      return fail(emit_errors::OPAQUE_READ, detailOf(info.span));
    }
    program_.dependencies.push_back(
        model_.elements[dependency.element].firstSlot + dependency.property);
  }
  program_.bindings.push_back(
      vm::BindingSpec{.target = group,
                      .codeBegin = begin,
                      .codeCount =
                          static_cast<std::uint32_t>(program_.code.size()) -
                          begin,
                      .dependencyBegin = dependencyBegin,
                      .dependencyCount =
                          static_cast<std::uint32_t>(dependencies.size())});
  return {};
}

void Emitter::emitDefault(vm::ValueType type)
{
  auto constant = vm::Constant{.type = type, .number = 0, .text = {}};
  push(vm::Opcode::pushConstant, type, constantIndex(std::move(constant)), 1);
}

Result<void> Emitter::buildElements()
{
  if (model_.elements.size() > vm::MAX_ELEMENTS) {
    return fail(emit_errors::TOO_LARGE, "more than elements allowed");
  }
  program_.elements.clear();
  program_.elements.reserve(model_.elements.size());
  for (const auto& element : model_.elements) {
    auto entry = vm::Element{.catalogIndex = std::nullopt,
                             .parent = element.parent == check::NO_INDEX
                                           ? vm::NO_PARENT
                                           : element.parent,
                             .firstSlot = element.firstSlot};
    switch (element.type.kind) {
      case check::ElementKind::catalog:
        entry.catalogIndex = element.type.index;
        break;
      case check::ElementKind::component:
        if (!element.root) {
          return fail(emit_errors::COMPONENT_INSTANCE);
        }
        break;
      case check::ElementKind::opaque:
        return fail(emit_errors::OPAQUE_ELEMENT);
      case check::ElementKind::unknown:
        return fail(emit_errors::MALFORMED_TREE);
    }
    program_.elements.push_back(entry);
  }
  if (const auto conflict = vm::findDefaultConflict(program_); conflict) {
    return fail(emit_errors::CONFLICTING_DEFAULTS,
                "slot " + std::to_string(*conflict));
  }
  return {};
}

Result<void> Emitter::checkLimits() const
{
  if (program_.constants.size() > vm::MAX_CONSTANTS) {
    return fail(emit_errors::TOO_LARGE, "more than constants allowed");
  }
  if (program_.code.size() > vm::MAX_CODE_INSTRUCTIONS) {
    return fail(emit_errors::TOO_LARGE, "more than instructions allowed");
  }
  return {};
}

std::string_view Emitter::nameText(check::Span span) const
{
  return std::string_view{source_}.substr(span.begin, span.length);
}

std::string Emitter::detailOf(check::Span span) const
{
  return std::string{nameText(span)};
}

std::uint32_t Emitter::here() const
{
  return static_cast<std::uint32_t>(program_.code.size());
}

void Emitter::push(vm::Opcode opcode, vm::ValueType type, std::uint32_t operand,
                   std::int64_t stackDelta)
{
  program_.code.push_back(
      vm::Instruction{.opcode = opcode, .type = type, .operand = operand});
  depth_ += stackDelta;
  maxDepth_ = std::max(maxDepth_, depth_);
}

void Emitter::patch(std::uint32_t instruction, std::uint32_t target)
{
  program_.code[instruction].operand = target * INSTRUCTION_BYTES;
}

std::uint32_t Emitter::constantIndex(vm::Constant constant)
{
  const auto key = std::tuple{static_cast<std::uint8_t>(constant.type),
                              constant.number, constant.text};
  const auto found = constantIndex_.find(key);
  if (found != constantIndex_.end()) {
    return found->second;
  }
  const auto index = static_cast<std::uint32_t>(program_.constants.size());
  constantIndex_.emplace(key, index);
  program_.constants.push_back(std::move(constant));
  return index;
}
}
