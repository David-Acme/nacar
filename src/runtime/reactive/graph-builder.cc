#include "runtime/reactive/graph-builder.hxx"

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"
#include "runtime/reactive/reactive-errors.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <numeric>
#include <vector>

namespace nacar::reactive
{
namespace
{
constexpr auto SOURCE_LEVEL = std::uint32_t{0};
constexpr auto DERIVED_MIN_LEVEL = std::uint32_t{1};
}

CellId GraphBuilder::addSource()
{
  kinds_.push_back(CellKind::source);
  bindings_.push_back(0);
  return static_cast<CellId>(kinds_.size() - 1);
}

CellId GraphBuilder::addDerived(BindingIndex binding)
{
  kinds_.push_back(CellKind::derived);
  bindings_.push_back(binding);
  return static_cast<CellId>(kinds_.size() - 1);
}

void GraphBuilder::addEdge(CellId from, CellId to)
{
  edges_.push_back(Edge{.from = from, .to = to});
}

Result<FrozenGraph> GraphBuilder::freeze() const
{
  const auto count = kinds_.size();
  for (const auto& edge : edges_) {
    if (edge.from >= count || edge.to >= count) {
      return fail(runtime_errors::UNKNOWN_CELL);
    }
    if (kinds_[edge.to] == CellKind::source) {
      return fail(runtime_errors::EDGE_INTO_SOURCE);
    }
  }

  auto outBegin = std::vector<std::uint32_t>(count + 1, 0);
  auto outTo = std::vector<CellId>(edges_.size());
  auto pending = std::vector<std::uint32_t>(count, 0);
  for (const auto& edge : edges_) {
    ++outBegin[edge.from + 1];
    ++pending[edge.to];
  }
  std::partial_sum(outBegin.begin(), outBegin.end(), outBegin.begin());
  auto outCursor = outBegin;
  for (const auto& edge : edges_) {
    outTo[outCursor[edge.from]++] = edge.to;
  }

  auto levels = std::vector<std::uint32_t>(count, SOURCE_LEVEL);
  auto ready = std::vector<CellId>{};
  for (auto cell = std::size_t{0}; cell < count; ++cell) {
    if (kinds_[cell] == CellKind::derived) {
      levels[cell] = DERIVED_MIN_LEVEL;
    }
    if (pending[cell] == 0) {
      ready.push_back(static_cast<CellId>(cell));
    }
  }
  for (auto next = std::size_t{0}; next < ready.size(); ++next) {
    const auto cell = ready[next];
    for (auto index = outBegin[cell]; index < outBegin[cell + 1]; ++index) {
      const auto dependent = outTo[index];
      levels[dependent] = std::max(levels[dependent], levels[cell] + 1);
      if (--pending[dependent] == 0) {
        ready.push_back(dependent);
      }
    }
  }
  if (ready.size() != count) {
    return fail(runtime_errors::CYCLE);
  }

  auto maxLevel = SOURCE_LEVEL;
  for (const auto level : levels) {
    maxLevel = std::max(maxLevel, level);
  }
  auto levelBegin = std::vector<std::uint32_t>(maxLevel + 2, 0);
  for (const auto level : levels) {
    ++levelBegin[level + 1];
  }
  std::partial_sum(levelBegin.begin(), levelBegin.end(), levelBegin.begin());

  auto frozen = FrozenGraph{};
  frozen.sourceCount_ = levelBegin[SOURCE_LEVEL + 1] - levelBegin[SOURCE_LEVEL];
  frozen.position_.resize(count);
  frozen.cellAt_.resize(count);
  frozen.bindings_.resize(count);
  auto levelCursor = levelBegin;
  for (auto cell = std::size_t{0}; cell < count; ++cell) {
    const auto position = levelCursor[levels[cell]]++;
    frozen.position_[cell] = position;
    frozen.cellAt_[position] = static_cast<CellId>(cell);
    frozen.bindings_[position] = bindings_[cell];
  }

  frozen.inputBegin_.assign(count + 1, 0);
  frozen.dependentBegin_.assign(count + 1, 0);
  frozen.inputs_.resize(edges_.size());
  frozen.dependents_.resize(edges_.size());
  for (const auto& edge : edges_) {
    ++frozen.inputBegin_[frozen.position_[edge.to] + 1];
    ++frozen.dependentBegin_[frozen.position_[edge.from] + 1];
  }
  std::partial_sum(frozen.inputBegin_.begin(), frozen.inputBegin_.end(),
                   frozen.inputBegin_.begin());
  std::partial_sum(frozen.dependentBegin_.begin(), frozen.dependentBegin_.end(),
                   frozen.dependentBegin_.begin());
  auto inputCursor = frozen.inputBegin_;
  auto dependentCursor = frozen.dependentBegin_;
  for (const auto& edge : edges_) {
    const auto from = frozen.position_[edge.from];
    const auto to = frozen.position_[edge.to];
    frozen.inputs_[inputCursor[to]++] = from;
    frozen.dependents_[dependentCursor[from]++] = to;
  }
  return frozen;
}
}
