#pragma once

#include "runtime/reactive/cell.hxx"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nacar::reactive
{
class GraphBuilder;

class FrozenGraph
{
public:
  std::size_t cellCount() const noexcept { return levels_.size(); }

  CellKind kind(CellId cell) const noexcept
  {
    return levels_[cell] == 0 ? CellKind::source : CellKind::derived;
  }

  std::uint32_t level(CellId cell) const noexcept { return levels_[cell]; }

  BindingIndex binding(CellId cell) const noexcept { return bindings_[cell]; }

  std::span<const CellId> inputs(CellId cell) const noexcept
  {
    return std::span<const CellId>{inputs_}.subspan(inputBegin_[cell],
                                                    inputBegin_[cell + 1] -
                                                        inputBegin_[cell]);
  }

  std::span<const CellId> dependents(CellId cell) const noexcept
  {
    return std::span<const CellId>{dependents_}
        .subspan(dependentBegin_[cell],
                 dependentBegin_[cell + 1] - dependentBegin_[cell]);
  }

  std::size_t liveBytes() const noexcept
  {
    return levels_.size() * sizeof(std::uint32_t) +
           bindings_.size() * sizeof(BindingIndex) +
           inputBegin_.size() * sizeof(std::uint32_t) +
           inputs_.size() * sizeof(CellId) +
           dependentBegin_.size() * sizeof(std::uint32_t) +
           dependents_.size() * sizeof(CellId);
  }

private:
  friend class GraphBuilder;

  std::vector<std::uint32_t> levels_;
  std::vector<BindingIndex> bindings_;
  std::vector<std::uint32_t> inputBegin_;
  std::vector<CellId> inputs_;
  std::vector<std::uint32_t> dependentBegin_;
  std::vector<CellId> dependents_;
};
}
