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

  auto frozen = FrozenGraph{};
  frozen.levels_.assign(count, SOURCE_LEVEL);
  frozen.bindings_ = bindings_;
  frozen.inputBegin_.assign(count + 1, 0);
  frozen.dependentBegin_.assign(count + 1, 0);
  frozen.inputs_.resize(edges_.size());
  frozen.dependents_.resize(edges_.size());
  for (auto cell = std::size_t{0}; cell < count; ++cell) {
    if (kinds_[cell] == CellKind::derived) {
      frozen.levels_[cell] = DERIVED_MIN_LEVEL;
    }
  }
  for (const auto& edge : edges_) {
    ++frozen.inputBegin_[edge.to + 1];
    ++frozen.dependentBegin_[edge.from + 1];
  }
  std::partial_sum(frozen.inputBegin_.begin(), frozen.inputBegin_.end(),
                   frozen.inputBegin_.begin());
  std::partial_sum(frozen.dependentBegin_.begin(), frozen.dependentBegin_.end(),
                   frozen.dependentBegin_.begin());
  auto inputCursor = frozen.inputBegin_;
  auto dependentCursor = frozen.dependentBegin_;
  for (const auto& edge : edges_) {
    frozen.inputs_[inputCursor[edge.to]++] = edge.from;
    frozen.dependents_[dependentCursor[edge.from]++] = edge.to;
  }

  auto pending = std::vector<std::uint32_t>(count, 0);
  auto ready = std::vector<CellId>{};
  for (auto cell = std::size_t{0}; cell < count; ++cell) {
    pending[cell] = frozen.inputBegin_[cell + 1] - frozen.inputBegin_[cell];
    if (pending[cell] == 0) {
      ready.push_back(static_cast<CellId>(cell));
    }
  }
  for (auto next = std::size_t{0}; next < ready.size(); ++next) {
    const auto cell = ready[next];
    for (const auto dependent : frozen.dependents(cell)) {
      frozen.levels_[dependent] =
          std::max(frozen.levels_[dependent], frozen.levels_[cell] + 1);
      if (--pending[dependent] == 0) {
        ready.push_back(dependent);
      }
    }
  }
  if (ready.size() != count) {
    return fail(runtime_errors::CYCLE);
  }
  return frozen;
}
}
