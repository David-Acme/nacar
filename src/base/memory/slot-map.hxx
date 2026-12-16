#pragma once

#include "base/memory/memory-errors.hxx"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <utility>
#include <vector>

namespace nacar::memory
{
inline constexpr std::uint32_t NULL_INDEX =
    std::numeric_limits<std::uint32_t>::max();
inline constexpr std::uint32_t UNLIMITED_GENERATION =
    std::numeric_limits<std::uint32_t>::max();

struct SlotHandle
{
  std::uint32_t index = NULL_INDEX;
  std::uint32_t generation = 0;

  friend bool operator==(const SlotHandle&, const SlotHandle&) = default;
};

static_assert(sizeof(SlotHandle) == 8);

template <typename Value, std::uint32_t GENERATION_LIMIT = UNLIMITED_GENERATION>
class SlotMap
{
  static_assert(GENERATION_LIMIT >= 1, "a slot needs one usable generation");

public:
  explicit SlotMap(std::size_t maxSlots = NULL_INDEX)
      : maxSlots_{maxSlots < NULL_INDEX ? maxSlots : NULL_INDEX}
  {
  }

  static constexpr std::size_t overheadPerSlot() noexcept
  {
    return sizeof(Slot) - sizeof(Value);
  }

  Result<SlotHandle> insert(Value value)
  {
    if (freeHead_ != NULL_INDEX) {
      const auto index = freeHead_;
      auto& slot = slots_[index];
      freeHead_ = slot.nextFree;
      slot.value.emplace(std::move(value));
      ++size_;
      return SlotHandle{.index = index, .generation = slot.generation};
    }
    if (slots_.size() >= maxSlots_) {
      return fail(memory_errors::SLOT_MAP_FULL);
    }
    const auto index = static_cast<std::uint32_t>(slots_.size());
    slots_.push_back(Slot{.value = std::move(value),
                          .generation = FIRST_GENERATION,
                          .nextFree = NULL_INDEX});
    ++size_;
    return SlotHandle{.index = index, .generation = FIRST_GENERATION};
  }

  bool erase(SlotHandle handle)
  {
    auto* const slot = occupied(handle);
    if (slot == nullptr) {
      return false;
    }
    slot->value.reset();
    --size_;
    if (slot->generation == GENERATION_LIMIT) {
      return true;
    }
    ++slot->generation;
    slot->nextFree = freeHead_;
    freeHead_ = handle.index;
    return true;
  }

  Value* find(SlotHandle handle)
  {
    auto* const slot = occupied(handle);
    if (slot == nullptr || !slot->value) {
      return nullptr;
    }
    return &*slot->value;
  }

  const Value* find(SlotHandle handle) const
  {
    const auto* const slot = occupied(handle);
    if (slot == nullptr || !slot->value) {
      return nullptr;
    }
    return &*slot->value;
  }

  std::size_t size() const noexcept { return size_; }

  template <typename Visitor>
  void forEach(Visitor visit)
  {
    for (auto position = std::size_t{0}; position < slots_.size(); ++position) {
      auto& slot = slots_[position];
      if (slot.value) {
        visit(handleAt(position, slot), *slot.value);
      }
    }
  }

  template <typename Visitor>
  void forEach(Visitor visit) const
  {
    for (auto position = std::size_t{0}; position < slots_.size(); ++position) {
      const auto& slot = slots_[position];
      if (slot.value) {
        visit(handleAt(position, slot), std::as_const(*slot.value));
      }
    }
  }

private:
  static constexpr std::uint32_t FIRST_GENERATION = 1;

  struct Slot
  {
    std::optional<Value> value;
    std::uint32_t generation = FIRST_GENERATION;
    std::uint32_t nextFree = NULL_INDEX;
  };

  static SlotHandle handleAt(std::size_t position, const Slot& slot)
  {
    return SlotHandle{.index = static_cast<std::uint32_t>(position),
                      .generation = slot.generation};
  }

  Slot* occupied(SlotHandle handle)
  {
    if (handle.index >= slots_.size()) {
      return nullptr;
    }
    auto& slot = slots_[handle.index];
    if (!slot.value || slot.generation != handle.generation) {
      return nullptr;
    }
    return &slot;
  }

  const Slot* occupied(SlotHandle handle) const
  {
    if (handle.index >= slots_.size()) {
      return nullptr;
    }
    const auto& slot = slots_[handle.index];
    if (!slot.value || slot.generation != handle.generation) {
      return nullptr;
    }
    return &slot;
  }

  std::size_t maxSlots_;
  std::vector<Slot> slots_;
  std::uint32_t freeHead_ = NULL_INDEX;
  std::size_t size_ = 0;
};
}
