#pragma once

#include "base/memory/slot-map.hxx"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nacar::scene
{
template <typename Value>
class ComponentTable final
{
public:
  void assign(std::uint32_t slot, const Value& value)
  {
    if (slot >= rowOfSlot_.size()) {
      rowOfSlot_.resize(static_cast<std::size_t>(slot) + 1U,
                        memory::NULL_INDEX);
    }
    if (rowOfSlot_[slot] != memory::NULL_INDEX) {
      rows_[rowOfSlot_[slot]] = value;
      return;
    }
    rowOfSlot_[slot] = static_cast<std::uint32_t>(rows_.size());
    rows_.push_back(value);
    slotOfRow_.push_back(slot);
  }

  const Value* find(std::uint32_t slot) const
  {
    if (slot >= rowOfSlot_.size() || rowOfSlot_[slot] == memory::NULL_INDEX) {
      return nullptr;
    }
    return &rows_[rowOfSlot_[slot]];
  }

  void erase(std::uint32_t slot)
  {
    if (slot >= rowOfSlot_.size() || rowOfSlot_[slot] == memory::NULL_INDEX) {
      return;
    }
    const auto row = rowOfSlot_[slot];
    const auto last = static_cast<std::uint32_t>(rows_.size() - 1U);
    if (row != last) {
      const auto moved = slotOfRow_[last];
      rows_[row] = rows_[last];
      slotOfRow_[row] = moved;
      rowOfSlot_[moved] = row;
    }
    rows_.pop_back();
    slotOfRow_.pop_back();
    rowOfSlot_[slot] = memory::NULL_INDEX;
  }

  std::size_t size() const { return rows_.size(); }

private:
  std::vector<std::uint32_t> rowOfSlot_;
  std::vector<std::uint32_t> slotOfRow_;
  std::vector<Value> rows_;
};
}
