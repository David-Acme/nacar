#pragma once

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph.hxx"
#include "runtime/vm/interpreter.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/slot-store.hxx"
#include "runtime/vm/verifier.hxx"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace nacar::vm
{
class Machine
{
public:
  Machine(Program program, VerifiedGraph verified);
  Machine(const Machine&) = delete;
  Machine& operator=(const Machine&) = delete;
  Machine(Machine&&) = delete;
  Machine& operator=(Machine&&) = delete;
  ~Machine();

  void start();
  Result<void> begin();
  Result<void> writeLength(std::uint32_t slot, std::int64_t value);
  Result<void> writeDuration(std::uint32_t slot, std::int64_t value);
  Result<void> writeBool(std::uint32_t slot, bool value);
  Result<void> writeColor(std::uint32_t slot, std::uint32_t value);
  Result<void> writeString(std::uint32_t slot, std::string_view value);
  Result<std::span<const std::uint32_t>> commit();

  const Program& program() const noexcept;
  Result<std::int64_t> number(std::uint32_t slot) const;
  Result<std::uint32_t> color(std::uint32_t slot) const;
  Result<std::string_view> text(std::uint32_t slot) const;

  std::size_t slotCount() const noexcept;
  std::size_t cellCount() const noexcept;
  std::size_t liveBytes() const noexcept;

private:
  Result<void> checkWritable(std::uint32_t slot, ValueType type) const;
  Result<void> writeNumber(std::uint32_t slot, ValueType type,
                           std::int64_t value);

  Program program_;
  SlotStore slots_;
  std::vector<std::uint32_t> representative_;
  std::vector<reactive::CellId> cellOfSlot_;
  std::vector<bool> writable_;
  std::vector<std::uint32_t> slotOfCell_;
  std::vector<reactive::BindingIndex> initialOrder_;
  std::vector<std::uint32_t> changed_;
  std::unique_ptr<Interpreter> interpreter_;
  std::unique_ptr<reactive::Graph> graph_;
};
}
