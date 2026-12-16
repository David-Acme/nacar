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
  std::size_t cellCount() const noexcept { return bindings_.size(); }

  std::size_t sourceCount() const noexcept { return sourceCount_; }

  CellKind kind(CellId cell) const noexcept
  {
    return position_[cell] < sourceCount_ ? CellKind::source
                                          : CellKind::derived;
  }

  std::uint32_t position(CellId cell) const noexcept { return position_[cell]; }

  CellId cell(std::uint32_t position) const noexcept
  {
    return cellAt_[position];
  }

  BindingIndex binding(std::uint32_t position) const noexcept
  {
    return bindings_[position];
  }

  std::span<const std::uint32_t> inputs(std::uint32_t position) const noexcept
  {
    return std::span<const std::uint32_t>{inputs_}
        .subspan(inputBegin_[position],
                 inputBegin_[position + 1] - inputBegin_[position]);
  }

  std::span<const std::uint32_t>
  dependents(std::uint32_t position) const noexcept
  {
    return std::span<const std::uint32_t>{dependents_}
        .subspan(dependentBegin_[position],
                 dependentBegin_[position + 1] - dependentBegin_[position]);
  }

  std::size_t liveBytes() const noexcept
  {
    return position_.capacity() * sizeof(std::uint32_t) +
           cellAt_.capacity() * sizeof(CellId) +
           bindings_.capacity() * sizeof(BindingIndex) +
           inputBegin_.capacity() * sizeof(std::uint32_t) +
           inputs_.capacity() * sizeof(std::uint32_t) +
           dependentBegin_.capacity() * sizeof(std::uint32_t) +
           dependents_.capacity() * sizeof(std::uint32_t);
  }

private:
  friend class GraphBuilder;

  std::size_t sourceCount_ = 0;
  std::vector<std::uint32_t> position_;
  std::vector<CellId> cellAt_;
  std::vector<BindingIndex> bindings_;
  std::vector<std::uint32_t> inputBegin_;
  std::vector<std::uint32_t> inputs_;
  std::vector<std::uint32_t> dependentBegin_;
  std::vector<std::uint32_t> dependents_;
};
}
