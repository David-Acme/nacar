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
  if (auto laid = buildLayout(); !laid) {
    return tl::unexpected(laid.error());
  }
  if (auto writers = markWriters(); !writers) {
    return tl::unexpected(writers.error());
  }
  if (auto emitted = emitBindings(); !emitted) {
    return tl::unexpected(emitted.error());
  }
  buildMasks();
  if (!deferred_) {
    return tl::unexpected(deferred_.error());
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

Result<void> Emitter::buildLayout()
{
  const auto components = model_.components.size();
  const auto elements = model_.elements.size();
  componentElements_.assign(components, {});
  bindingsOf_.assign(components, {});
  localIndex_.assign(elements, 0);
  slotOwner_.clear();
  for (auto element = std::uint32_t{0}; element < elements; ++element) {
    const auto& info = model_.elements[element];
    localIndex_[element] =
        static_cast<std::uint32_t>(componentElements_[info.component].size());
    componentElements_[info.component].push_back(element);
    for (auto local = std::uint32_t{0}; local < info.slotCount; ++local) {
      slotOwner_.emplace_back(element, local);
    }
  }
  for (auto binding = std::uint32_t{0}; binding < model_.bindings.size();
       ++binding) {
    bindingsOf_[model_.elements[model_.bindings[binding].element].component]
        .push_back(binding);
  }
  boundLocals_.assign(elements, {});
  for (const auto& binding : model_.bindings) {
    if (binding.kind != check::BindingKind::handler &&
        binding.target != check::OPAQUE_PROPERTY) {
      boundLocals_[binding.element].push_back(binding.target);
    }
  }
  for (const auto& alias : model_.aliases) {
    if (alias.property != check::OPAQUE_PROPERTY) {
      boundLocals_[alias.element].push_back(alias.property);
    }
  }
  frames_.clear();
  for (auto component = std::uint32_t{0}; component < components; ++component) {
    const auto size = componentElements_[component].size();
    frames_.push_back(Frame{.component = component,
                            .slotBase = std::vector<std::uint32_t>(size),
                            .element = std::vector<std::uint32_t>(size)});
  }
  program_.elements.clear();
  slotTypes_.clear();
  for (auto frame = std::uint32_t{0}; frame < components; ++frame) {
    expanding_ = {frames_[frame].component};
    if (auto laid = layoutFrame(frame); !laid) {
      return laid;
    }
  }
  program_.slotTypes = slotTypes_;
  buildGroups();
  buildUnits();
  return {};
}

Result<void> Emitter::layoutFrame(std::uint32_t frame)
{
  const auto component = frames_[frame].component;
  const auto root = model_.components[component].root;
  const auto copy = frame >= model_.components.size();
  for (const auto element : componentElements_[component]) {
    if (copy && element == root) {
      continue;
    }
    const auto& info = model_.elements[element];
    if (deferred_ && info.type.kind == check::ElementKind::opaque) {
      deferred_ = fail(emit_errors::OPAQUE_ELEMENT, detailOf(info.span));
    }
    if (deferred_ && info.type.kind == check::ElementKind::unknown) {
      deferred_ = fail(emit_errors::MALFORMED_TREE, detailOf(info.span));
    }
    if (program_.elements.size() >= vm::MAX_ELEMENTS) {
      return fail(emit_errors::TOO_LARGE, "more than elements allowed");
    }
    const auto base = static_cast<std::uint32_t>(slotTypes_.size());
    for (auto local = std::uint32_t{0}; local < info.slotCount; ++local) {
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
    if (slotTypes_.size() > vm::MAX_SLOTS) {
      return fail(emit_errors::TOO_LARGE, "more than slots allowed");
    }
    const auto parent = info.parent == check::NO_INDEX
                            ? vm::NO_PARENT
                            : frames_[frame].element[localIndex_[info.parent]];
    auto entry = vm::Element{.catalogIndex = std::nullopt,
                             .parent = parent,
                             .firstSlot = base};
    if (info.type.kind == check::ElementKind::catalog) {
      entry.catalogIndex = info.type.index;
    }
    if (info.type.kind == check::ElementKind::component &&
        model_.components[info.type.index].kind ==
            check::ComponentKind::state) {
      entry.role = vm::ElementRole::state;
    }
    const auto index = static_cast<std::uint32_t>(program_.elements.size());
    program_.elements.push_back(entry);
    frames_[frame].slotBase[localIndex_[element]] = base;
    frames_[frame].element[localIndex_[element]] = index;
    if (info.type.kind == check::ElementKind::component && !info.root) {
      if (auto expanded = expandInstance(
              Placement{.element = element, .index = index, .base = base});
          !expanded) {
        return expanded;
      }
    }
  }
  return {};
}

Result<void> Emitter::expandInstance(Placement placement)
{
  const auto [element, index, base] = placement;
  const auto& info = model_.elements[element];
  const auto target = info.type.index;
  for (const auto ancestor : expanding_) {
    if (ancestor == target) {
      return fail(emit_errors::RECURSIVE_INSTANCE, detailOf(info.span));
    }
  }
  const auto child = static_cast<std::uint32_t>(frames_.size());
  const auto size = componentElements_[target].size();
  frames_.push_back(Frame{.component = target,
                          .slotBase = std::vector<std::uint32_t>(size),
                          .element = std::vector<std::uint32_t>(size),
                          .instance = element});
  const auto position = localIndex_[model_.components[target].root];
  frames_[child].slotBase[position] = base;
  frames_[child].element[position] = index;
  expanding_.push_back(target);
  auto laid = layoutFrame(child);
  expanding_.pop_back();
  return laid;
}

std::uint32_t Emitter::progSlot(ProgSlotParams params) const
{
  return frames_[params.frame].slotBase[localIndex_[params.element]] +
         params.local;
}

void Emitter::buildGroups()
{
  const auto slots = slotTypes_.size();
  explicit_.assign(slots, false);
  auto parent = std::vector<std::uint32_t>(slots);
  for (auto slot = std::uint32_t{0}; slot < slots; ++slot) {
    parent[slot] = slot;
  }
  const auto find = [&parent](std::uint32_t slot) {
    while (parent[slot] != slot) {
      parent[slot] = parent[parent[slot]];
      slot = parent[slot];
    }
    return slot;
  };
  for (auto frame = std::uint32_t{0}; frame < frames_.size(); ++frame) {
    for (const auto element : componentElements_[frames_[frame].component]) {
      const auto& info = model_.elements[element];
      for (auto local = std::uint32_t{0}; local < info.slotCount; ++local) {
        const auto member = info.firstSlot + local;
        const auto representative = model_.storage[member];
        if (representative == member) {
          continue;
        }
        const auto [owner, ownerLocal] = slotOwner_[representative];
        const auto a = find(progSlot(ProgSlotParams{.frame = frame,
                                                    .element = element,
                                                    .local = local}));
        const auto b = find(progSlot(ProgSlotParams{.frame = frame,
                                                    .element = owner,
                                                    .local = ownerLocal}));
        if (a != b) {
          parent[std::max(a, b)] = std::min(a, b);
        }
      }
    }
  }
  auto chosen = std::vector<std::uint32_t>(slots, check::NO_INDEX);
  for (auto frame = std::uint32_t{0}; frame < frames_.size(); ++frame) {
    for (const auto& alias : model_.aliases) {
      if (model_.elements[alias.element].component !=
              frames_[frame].component ||
          alias.property == check::OPAQUE_PROPERTY ||
          alias.pathProperty == check::OPAQUE_PROPERTY) {
        continue;
      }
      const auto leftSlot = progSlot(ProgSlotParams{.frame = frame,
                                                    .element = alias.element,
                                                    .local = alias.property});
      const auto path = progSlot(ProgSlotParams{.frame = frame,
                                                .element = alias.pathElement,
                                                .local = alias.pathProperty});
      explicit_[leftSlot] = true;
      explicit_[path] = true;
      chosen[find(leftSlot)] = path;
    }
  }
  programGroup_.assign(slots, 0);
  for (auto slot = std::uint32_t{0}; slot < slots; ++slot) {
    const auto root = find(slot);
    programGroup_[slot] = chosen[root] == check::NO_INDEX ? root : chosen[root];
  }
  program_.groups = programGroup_;
}

void Emitter::buildUnits()
{
  units_.clear();
  for (auto frame = std::uint32_t{0}; frame < frames_.size(); ++frame) {
    const auto copy = frame >= model_.components.size();
    const auto root = model_.components[frames_[frame].component].root;
    for (const auto binding : bindingsOf_[frames_[frame].component]) {
      const auto& info = model_.bindings[binding];
      if (copy && info.element == root &&
          overridden(frames_[frame].instance, info.target)) {
        continue;
      }
      units_.push_back(Unit{.frame = frame, .binding = binding});
    }
  }
}

bool Emitter::overridden(const std::uint32_t instance,
                         const std::uint32_t local) const
{
  const auto& bound = boundLocals_[instance];
  return std::ranges::find(bound, local) != bound.end();
}

Result<void> Emitter::markWriters()
{
  const auto slots = slotTypes_.size();
  hasAssignment_.assign(slots, false);
  for (const auto& unit : units_) {
    const auto& binding = model_.bindings[unit.binding];
    if (binding.kind == check::BindingKind::assignment &&
        binding.target != check::OPAQUE_PROPERTY) {
      hasAssignment_[programGroup_[progSlot(
          ProgSlotParams{.frame = unit.frame,
                         .element = binding.element,
                         .local = binding.target})]] = true;
    }
  }
  auto initializers = std::vector<std::uint32_t>(slots, 0);
  for (const auto& unit : units_) {
    const auto& binding = model_.bindings[unit.binding];
    if (binding.kind != check::BindingKind::initializer ||
        binding.target == check::OPAQUE_PROPERTY) {
      continue;
    }
    const auto group =
        programGroup_[progSlot(ProgSlotParams{.frame = unit.frame,
                                              .element = binding.element,
                                              .local = binding.target})];
    if (!hasAssignment_[group] && ++initializers[group] > 1) {
      return fail(emit_errors::DUPLICATE_WRITER,
                  "storage group " + std::to_string(group));
    }
  }
  return {};
}

Result<void> Emitter::emitBindings()
{
  for (const auto& unit : units_) {
    const auto& info = model_.bindings[unit.binding];
    if (info.kind == check::BindingKind::handler) {
      return fail(emit_errors::HANDLER_NOT_BUILT, detailOf(info.span));
    }
    if (info.target == check::OPAQUE_PROPERTY) {
      return fail(emit_errors::OPAQUE_WRITE, detailOf(info.span));
    }
    const auto slot = progSlot(ProgSlotParams{.frame = unit.frame,
                                              .element = info.element,
                                              .local = info.target});
    if (info.kind == check::BindingKind::initializer &&
        hasAssignment_[programGroup_[slot]]) {
      continue;
    }
    if (auto emitted = emitBinding(unit); !emitted) {
      return emitted;
    }
    explicit_[slot] = true;
  }
  return {};
}

void Emitter::buildMasks()
{
  for (auto frame = std::uint32_t{0}; frame < frames_.size(); ++frame) {
    const auto copy = frame >= model_.components.size();
    const auto component = frames_[frame].component;
    const auto root = model_.components[component].root;
    for (const auto element : componentElements_[component]) {
      if (copy && element == root) {
        continue;
      }
      auto mask = std::uint32_t{0};
      for (auto local = std::uint32_t{0}; local < explicitBits(element);
           ++local) {
        if (explicit_[progSlot(ProgSlotParams{.frame = frame,
                                              .element = element,
                                              .local = local})]) {
          mask |= std::uint32_t{1} << local;
        }
      }
      program_.elements[frames_[frame].element[localIndex_[element]]]
          .explicitMask = mask;
    }
  }
}

std::uint32_t Emitter::explicitBits(std::uint32_t element) const
{
  const auto& info = model_.elements[element];
  switch (info.type.kind) {
    case check::ElementKind::catalog:
      return static_cast<std::uint32_t>(
          catalog::catalogElements()[info.type.index].properties.size());
    case check::ElementKind::component:
      return check::itemBase(model_.components[info.type.index].kind ==
                             check::ComponentKind::state);
    default:
      return 0U;
  }
}

Result<void> Emitter::emitBinding(const Unit& unit)
{
  activeFrame_ = unit.frame;
  const auto binding = unit.binding;
  const auto& info = model_.bindings[binding];
  const auto slot = progSlot(ProgSlotParams{.frame = activeFrame_,
                                            .element = info.element,
                                            .local = info.target});
  const auto group = programGroup_[slot];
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
        progSlot(ProgSlotParams{.frame = activeFrame_,
                                .element = dependency.element,
                                .local = dependency.property}));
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
