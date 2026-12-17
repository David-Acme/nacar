#pragma once

#include "runtime/vm/machine.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>

namespace nacar::fuzz
{
inline void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

inline bool hasPrefix(const Error& error, std::string_view prefix)
{
  return error.definition != nullptr &&
         std::string_view{error.definition->code}.starts_with(prefix);
}

inline void exerciseMachine(vm::Machine& machine,
                            std::span<const std::uint8_t> bytes)
{
  require(machine.begin().has_value());
  for (auto slot = std::uint32_t{0}; slot < machine.slotCount(); ++slot) {
    const auto seed =
        bytes.empty()
            ? std::int64_t{0}
            : static_cast<std::int64_t>(bytes[slot % bytes.size()]) - 128;
    static_cast<void>(machine.writeLength(slot, seed * 1000000));
    static_cast<void>(machine.writeDuration(slot, seed));
    static_cast<void>(machine.writeBool(slot, seed % 2 == 0));
    static_cast<void>(machine.writeString(slot, seed % 2 == 0 ? "ab" : "b"));
  }
  const auto changed = machine.commit();
  require(changed.has_value());
  for (const auto slot : *changed) {
    require(slot < machine.slotCount());
  }
  for (auto slot = std::uint32_t{0}; slot < machine.slotCount(); ++slot) {
    static_cast<void>(machine.number(slot));
    static_cast<void>(machine.text(slot));
  }
}
}
