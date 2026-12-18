#include "compiler/check/check-errors.hxx"
#include "compiler/check/check.hxx"
#include "compiler/check/checker.hxx"
#include "runtime/catalog/element-catalog.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::check
{
namespace
{
struct Edge
{
  std::uint32_t from = 0;
  std::uint32_t to = 0;
  std::uint32_t binding = 0;
};

struct Frame
{
  std::uint32_t node = 0;
  std::uint32_t next = 0;
};

enum class Color : std::uint8_t
{
  white,
  gray,
  black
};
}

void Checker::finishGraph()
{
  for (const auto& alias : model_.aliases) {
    if (alias.property != OPAQUE_PROPERTY && alias.pathElement != NO_INDEX &&
        alias.pathProperty != OPAQUE_PROPERTY) {
      unionSlots(slotOf(alias.element, alias.property),
                 slotOf(alias.pathElement, alias.pathProperty));
    }
  }
  for (auto slot = std::uint32_t{0}; slot < model_.storage.size(); ++slot) {
    model_.storage[slot] = findSlot(slot);
  }
  reportDuplicates();
  reportUnsetGeometry();
  findCycles();
}

void Checker::unionSlots(std::uint32_t left, std::uint32_t right)
{
  const auto first = findSlot(left);
  const auto second = findSlot(right);
  if (first != second) {
    model_.storage[std::max(first, second)] = std::min(first, second);
  }
}

std::uint32_t Checker::findSlot(std::uint32_t slot)
{
  while (model_.storage[slot] != slot) {
    model_.storage[slot] = model_.storage[model_.storage[slot]];
    slot = model_.storage[slot];
  }
  return slot;
}

void Checker::reportDuplicates()
{
  if (bindEvents_.empty()) {
    return;
  }
  auto owners = std::vector<std::uint32_t>(model_.storage.size(), NO_INDEX);
  for (const auto& event : bindEvents_) {
    const auto storage = model_.storage[event.slot];
    if (owners[storage] == NO_INDEX) {
      owners[storage] = event.slot;
    }
    else {
      report(check_errors::DUPLICATE_BINDING, event.span,
             slotLabel(event.slot));
    }
  }
}

void Checker::reportUnsetGeometry()
{
  auto explicitSlot = std::vector<bool>(model_.storage.size(), false);
  for (const auto& binding : model_.bindings) {
    if (binding.kind != BindingKind::handler &&
        binding.target != OPAQUE_PROPERTY) {
      explicitSlot[slotOf(binding.element, binding.target)] = true;
    }
  }
  for (const auto& alias : model_.aliases) {
    if (alias.property != OPAQUE_PROPERTY) {
      explicitSlot[slotOf(alias.element, alias.property)] = true;
    }
    if (alias.pathElement != NO_INDEX &&
        alias.pathProperty != OPAQUE_PROPERTY) {
      explicitSlot[slotOf(alias.pathElement, alias.pathProperty)] = true;
    }
  }
  const auto isState = [this](const std::uint32_t element) {
    const auto& type = model_.elements[element].type;
    return type.kind == ElementKind::component &&
           model_.components[type.index].kind == ComponentKind::state;
  };
  for (auto element = std::uint32_t{0}; element < model_.elements.size();
       ++element) {
    const auto& type = model_.elements[element].type;
    if (model_.elements[element].root || type.kind != ElementKind::component ||
        isState(element)) {
      continue;
    }
    const auto root = model_.components[type.index].root;
    for (auto local = std::uint32_t{0}; local < catalog::ITEM_PROPERTY_COUNT;
         ++local) {
      if (explicitSlot[slotOf(root, local)]) {
        explicitSlot[slotOf(element, local)] = true;
      }
    }
  }
  for (auto index = std::uint32_t{0}; index < model_.bindings.size(); ++index) {
    const auto& binding = model_.bindings[index];
    if (binding.kind == BindingKind::handler) {
      continue;
    }
    auto unset = std::string{};
    for (const auto& dependency : model_.dependenciesOf(index)) {
      if (isState(dependency.element) ||
          dependency.property >= catalog::ITEM_PROPERTY_COUNT ||
          explicitSlot[slotOf(dependency.element, dependency.property)]) {
        continue;
      }
      if (!unset.empty()) {
        unset += ", ";
      }
      unset +=
          elementLabel(dependency.element) + "." +
          std::string{propertyName(dependency.element, dependency.property)};
    }
    if (!unset.empty()) {
      report(check_errors::UNSET_GEOMETRY_READ, binding.span, unset);
    }
  }
}

void Checker::findCycles()
{
  const auto nodes = static_cast<std::uint32_t>(model_.storage.size());
  const auto forEachEdge = [this](const auto& visit) {
    for (auto index = std::uint32_t{0}; index < model_.bindings.size();
         ++index) {
      const auto& binding = model_.bindings[index];
      if (binding.kind == BindingKind::handler ||
          binding.target == OPAQUE_PROPERTY) {
        continue;
      }
      const auto from = model_.storage[slotOf(binding.element, binding.target)];
      for (const auto& dependency : model_.dependenciesOf(index)) {
        if (dependency.property != OPAQUE_PROPERTY) {
          visit(Edge{.from = from,
                     .to = model_.storage[slotOf(dependency.element,
                                                 dependency.property)],
                     .binding = index});
        }
      }
    }
  };

  auto offsets = std::vector<std::uint32_t>(std::size_t{nodes} + 1U, 0U);
  forEachEdge([&offsets](const Edge& edge) { ++offsets[edge.from + 1U]; });
  std::partial_sum(offsets.begin(), offsets.end(), offsets.begin());
  const auto edges = offsets[nodes];
  auto fill = offsets;
  auto targets = std::vector<std::uint32_t>(edges, NO_INDEX);
  auto owners = std::vector<std::uint32_t>(edges, NO_INDEX);
  forEachEdge([&](const Edge& edge) {
    const auto at = fill[edge.from]++;
    targets[at] = edge.to;
    owners[at] = edge.binding;
  });

  auto colors = std::vector<Color>(nodes, Color::white);
  auto stackPosition = std::vector<std::uint32_t>(nodes, NO_INDEX);
  auto stack = std::vector<Frame>{};
  auto cycle = std::vector<std::uint32_t>{};
  auto reported = std::uint32_t{0};
  for (auto start = std::uint32_t{0}; start < nodes; ++start) {
    if (colors[start] != Color::white) {
      continue;
    }
    colors[start] = Color::gray;
    stackPosition[start] = 0;
    stack.push_back(Frame{.node = start, .next = offsets[start]});
    while (!stack.empty()) {
      auto& top = stack.back();
      if (top.next == offsets[top.node + 1U]) {
        colors[top.node] = Color::black;
        stackPosition[top.node] = NO_INDEX;
        stack.pop_back();
        continue;
      }
      const auto edge = top.next++;
      const auto to = targets[edge];
      if (colors[to] == Color::gray) {
        if (reported < MAX_CHECK_DIAGNOSTICS) {
          cycle.clear();
          for (auto at = stackPosition[to]; at < stack.size(); ++at) {
            cycle.push_back(stack[at].node);
          }
          cycle.push_back(to);
          reportCycle(owners[edge], cycle);
          ++reported;
        }
      }
      else if (colors[to] == Color::white) {
        colors[to] = Color::gray;
        stackPosition[to] = static_cast<std::uint32_t>(stack.size());
        stack.push_back(Frame{.node = to, .next = offsets[to]});
      }
    }
  }
}

void Checker::reportCycle(std::uint32_t binding,
                          std::span<const std::uint32_t> cycle)
{
  auto detail = std::string{};
  for (const auto node : cycle) {
    if (!detail.empty()) {
      detail += " -> ";
    }
    detail += slotLabel(node);
  }
  report(check_errors::BINDING_CYCLE, model_.bindings[binding].span,
         std::move(detail));
}

std::uint32_t Checker::slotOf(std::uint32_t element, std::uint32_t local) const
{
  return model_.elements[element].firstSlot + local;
}

std::uint32_t Checker::elementOfSlot(std::uint32_t slot) const
{
  const auto found = std::ranges::upper_bound(model_.elements, slot, {},
                                              &ElementInfo::firstSlot);
  return static_cast<std::uint32_t>(found - model_.elements.begin() - 1);
}

std::string Checker::slotLabel(std::uint32_t slot)
{
  const auto element = elementOfSlot(slot);
  const auto local = slot - model_.elements[element].firstSlot;
  return elementLabel(element) + "." +
         std::string{propertyName(element, local)};
}

std::string Checker::elementLabel(std::uint32_t element)
{
  const auto& info = model_.elements[element];
  if (info.id.length != 0) {
    return std::string{nameText(info.id)};
  }
  if (info.root) {
    return std::string{nameText(model_.components[info.component].name)};
  }
  return std::string{nameText(info.typeName)};
}

std::string_view Checker::propertyName(std::uint32_t element,
                                       std::uint32_t local)
{
  const auto& info = model_.elements[element];
  if (info.type.kind == ElementKind::catalog) {
    return catalog::catalogElements()[info.type.index].properties[local].name;
  }
  const auto& component = model_.components[info.type.index];
  const auto base = itemBase(component.kind == ComponentKind::state);
  if (local < base) {
    return catalog::catalogElements()[catalog::ITEM_ELEMENT]
        .properties[local]
        .name;
  }
  return nameText(
      model_.properties[component.firstProperty + (local - base)].name);
}
}
