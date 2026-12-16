#pragma once

#include "runtime/vm/program.hxx"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::vm
{
class SlotStore
{
public:
  explicit SlotStore(const std::vector<ValueType>& types)
      : types_{types}, numbers_(types.size(), 0), texts_(types.size())
  {
  }

  std::size_t size() const noexcept { return types_.size(); }

  ValueType type(std::uint32_t slot) const noexcept { return types_[slot]; }

  std::int64_t number(std::uint32_t slot) const noexcept
  {
    return numbers_[slot];
  }

  const std::string& text(std::uint32_t slot) const noexcept
  {
    return texts_[slot];
  }

  void setNumber(std::uint32_t slot, std::int64_t value) noexcept
  {
    numbers_[slot] = value;
  }

  void setText(std::uint32_t slot, std::string_view value)
  {
    texts_[slot].assign(value);
  }

  std::size_t liveBytes() const noexcept
  {
    auto bytes = types_.capacity() * sizeof(ValueType) +
                 numbers_.capacity() * sizeof(std::int64_t) +
                 texts_.capacity() * sizeof(std::string);
    for (const auto& text : texts_) {
      bytes += text.capacity();
    }
    return bytes;
  }

private:
  std::vector<ValueType> types_;
  std::vector<std::int64_t> numbers_;
  std::vector<std::string> texts_;
};
}
