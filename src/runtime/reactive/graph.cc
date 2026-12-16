#include "runtime/reactive/graph.hxx"

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"
#include "runtime/reactive/reactive-errors.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <utility>

namespace nacar::reactive
{
namespace
{
constexpr auto STALE_FLAG = std::uint8_t{1};
constexpr auto INPUT_CHANGED_FLAG = std::uint8_t{2};
constexpr auto OBSERVED_FLAG = std::uint8_t{4};
constexpr auto VISITED_FLAG = std::uint8_t{8};
}

Graph::Graph(FrozenGraph frozen, Evaluator& evaluator)
    : frozen_{std::move(frozen)}, evaluator_{evaluator},
      flags_(frozen_.cellCount(), std::uint8_t{0}),
      changedAt_(frozen_.cellCount(), std::uint64_t{0})
{
  const auto count = frozen_.cellCount();
  observed_.reserve(count);
  work_.reserve(count);
  needed_.reserve(count);
  changed_.reserve(count);
}

Result<void> Graph::observe(CellId cell)
{
  if (cell >= frozen_.cellCount()) {
    return fail(runtime_errors::UNKNOWN_CELL);
  }
  if (isSet(cell, OBSERVED_FLAG)) {
    return {};
  }
  setFlag(cell, OBSERVED_FLAG);
  observed_.push_back(cell);
  if (isSet(cell, STALE_FLAG)) {
    pending_ = true;
  }
  return {};
}

Result<void> Graph::begin()
{
  if (open_) {
    return fail(runtime_errors::TRANSACTION_OPEN);
  }
  open_ = true;
  ++transaction_;
  return {};
}

Result<void> Graph::write(CellId source)
{
  if (!open_) {
    return fail(runtime_errors::NO_TRANSACTION);
  }
  if (source >= frozen_.cellCount()) {
    return fail(runtime_errors::UNKNOWN_CELL);
  }
  if (frozen_.kind(source) != CellKind::source) {
    return fail(runtime_errors::NOT_A_SOURCE);
  }
  if (derivedRead_) {
    return fail(runtime_errors::WRITE_AFTER_READ);
  }
  changedAt_[source] = transaction_;
  pending_ = true;
  for (const auto dependent : frozen_.dependents(source)) {
    setFlag(dependent, INPUT_CHANGED_FLAG);
    markStale(dependent);
  }
  while (!work_.empty()) {
    const auto cell = work_.back();
    work_.pop_back();
    for (const auto dependent : frozen_.dependents(cell)) {
      markStale(dependent);
    }
  }
  return {};
}

Result<void> Graph::read(CellId cell)
{
  if (!open_) {
    return fail(runtime_errors::NO_TRANSACTION);
  }
  if (cell >= frozen_.cellCount()) {
    return fail(runtime_errors::UNKNOWN_CELL);
  }
  if (frozen_.kind(cell) == CellKind::source) {
    return {};
  }
  derivedRead_ = true;
  settle(std::span<const CellId>{&cell, 1});
  return {};
}

Result<std::span<const CellId>> Graph::commit()
{
  if (!open_) {
    return fail(runtime_errors::NO_TRANSACTION);
  }
  changed_.clear();
  if (pending_) {
    settle(observed_);
    for (const auto cell : observed_) {
      if (changedAt_[cell] == transaction_) {
        changed_.push_back(cell);
      }
    }
  }
  pending_ = false;
  open_ = false;
  derivedRead_ = false;
  return std::span<const CellId>{changed_};
}

std::size_t Graph::liveBytes() const noexcept
{
  return frozen_.liveBytes() + flags_.size() * sizeof(std::uint8_t) +
         changedAt_.size() * sizeof(std::uint64_t) +
         observed_.size() * sizeof(CellId);
}

void Graph::markStale(CellId cell)
{
  if (isSet(cell, STALE_FLAG)) {
    return;
  }
  setFlag(cell, STALE_FLAG);
  work_.push_back(cell);
}

void Graph::addNeeded(CellId cell)
{
  if (!isSet(cell, STALE_FLAG) || isSet(cell, VISITED_FLAG)) {
    return;
  }
  setFlag(cell, VISITED_FLAG);
  needed_.push_back(cell);
}

void Graph::settle(std::span<const CellId> roots)
{
  needed_.clear();
  for (const auto root : roots) {
    addNeeded(root);
  }
  for (auto next = std::size_t{0}; next < needed_.size(); ++next) {
    for (const auto input : frozen_.inputs(needed_[next])) {
      addNeeded(input);
    }
  }
  std::ranges::sort(needed_, [this](CellId left, CellId right) {
    if (frozen_.level(left) != frozen_.level(right)) {
      return frozen_.level(left) < frozen_.level(right);
    }
    return left < right;
  });
  for (const auto cell : needed_) {
    clearFlag(cell, VISITED_FLAG);
    if (isSet(cell, INPUT_CHANGED_FLAG) &&
        evaluator_.evaluate(frozen_.binding(cell))) {
      changedAt_[cell] = transaction_;
      for (const auto dependent : frozen_.dependents(cell)) {
        setFlag(dependent, INPUT_CHANGED_FLAG);
      }
    }
    clearFlag(cell, STALE_FLAG);
    clearFlag(cell, INPUT_CHANGED_FLAG);
  }
}

bool Graph::isSet(CellId cell, std::uint8_t flag) const
{
  return (flags_[cell] & flag) != 0;
}

void Graph::setFlag(CellId cell, std::uint8_t flag)
{
  flags_[cell] = static_cast<std::uint8_t>(flags_[cell] | flag);
}

void Graph::clearFlag(CellId cell, std::uint8_t flag)
{
  if (isSet(cell, flag)) {
    flags_[cell] = static_cast<std::uint8_t>(flags_[cell] - flag);
  }
}
}
