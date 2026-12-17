#include "runtime/vm/machine.hxx"

#include "runtime/catalog/element-catalog.hxx"
#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph.hxx"
#include "runtime/vm/interpreter.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/verifier.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::vm
{
Machine::Machine(Program program, VerifiedGraph verified)
    : program_{std::move(program)}, slots_{program_.slotTypes},
      representative_{program_.groups},
      cellOfSlot_{std::move(verified.cellOfSlot)},
      writable_(program_.slotTypes.size(), false),
      slotOfCell_(verified.graph.cellCount(), 0)
{
  for (auto slot = std::size_t{0}; slot < cellOfSlot_.size(); ++slot) {
    writable_[slot] =
        verified.graph.kind(cellOfSlot_[slot]) == reactive::CellKind::source;
    if (representative_[slot] == slot) {
      slotOfCell_[cellOfSlot_[slot]] = static_cast<std::uint32_t>(slot);
    }
  }
  const auto catalogs = catalog::catalogElements();
  for (const auto& element : program_.elements) {
    if (!element.catalogIndex || *element.catalogIndex >= catalogs.size()) {
      continue;
    }
    const auto& properties = catalogs[*element.catalogIndex].properties;
    for (auto local = std::size_t{0}; local < properties.size(); ++local) {
      const auto slot = element.firstSlot + local;
      if (!writable_[slot] || representative_[slot] != slot) {
        continue;
      }
      const auto& property = properties[local];
      if (property.type == catalog::PropertyType::string) {
        slots_.setText(representative_[slot], property.defaultText);
      }
      else {
        slots_.setNumber(representative_[slot], property.defaultNumber);
      }
    }
  }
  for (auto position = static_cast<std::uint32_t>(verified.graph.sourceCount());
       position < verified.graph.cellCount(); ++position) {
    initialOrder_.push_back(verified.graph.binding(position));
  }
  changed_.reserve(slotOfCell_.size());
  interpreter_ = std::make_unique<Interpreter>(program_, slots_);
  graph_ = std::make_unique<reactive::Graph>(std::move(verified.graph),
                                             *interpreter_);
}

Machine::~Machine() = default;

void Machine::start()
{
  graph_->observeAll();
  for (const auto binding : initialOrder_) {
    interpreter_->evaluate(binding);
  }
}

Result<void> Machine::begin()
{
  return graph_->begin();
}

Result<void> Machine::checkWritable(std::uint32_t slot, ValueType type) const
{
  if (slot >= slots_.size()) {
    return fail(vm_errors::UNKNOWN_SLOT, std::to_string(slot));
  }
  if (slots_.type(slot) != type) {
    return fail(vm_errors::TYPE_MISMATCH, "slot " + std::to_string(slot));
  }
  if (!writable_[slot]) {
    return fail(vm_errors::NOT_A_SOURCE, "slot " + std::to_string(slot));
  }
  return {};
}

Result<void> Machine::writeNumber(std::uint32_t slot, ValueType type,
                                  std::int64_t value)
{
  if (auto checked = checkWritable(slot, type); !checked) {
    return checked;
  }
  if (auto written = graph_->write(cellOfSlot_[slot]); !written) {
    return written;
  }
  slots_.setNumber(representative_[slot], value);
  return {};
}

Result<void> Machine::writeLength(std::uint32_t slot, std::int64_t value)
{
  return writeNumber(slot, ValueType::length, value);
}

Result<void> Machine::writeDuration(std::uint32_t slot, std::int64_t value)
{
  return writeNumber(slot, ValueType::duration, value);
}

Result<void> Machine::writeBool(std::uint32_t slot, bool value)
{
  return writeNumber(slot, ValueType::boolean, value ? 1 : 0);
}

Result<void> Machine::writeColor(std::uint32_t slot, std::uint32_t value)
{
  return writeNumber(slot, ValueType::color, value);
}

Result<void> Machine::writeString(std::uint32_t slot, std::string_view value)
{
  if (auto checked = checkWritable(slot, ValueType::string); !checked) {
    return checked;
  }
  if (auto written = graph_->write(cellOfSlot_[slot]); !written) {
    return written;
  }
  slots_.setText(representative_[slot], value);
  return {};
}

Result<std::span<const std::uint32_t>> Machine::commit()
{
  auto committed = graph_->commit();
  if (!committed) {
    return tl::unexpected(committed.error());
  }
  changed_.clear();
  for (const auto cell : *committed) {
    changed_.push_back(slotOfCell_[cell]);
  }
  return std::span<const std::uint32_t>{changed_};
}

const Program& Machine::program() const noexcept
{
  return program_;
}

Result<std::int64_t> Machine::number(std::uint32_t slot) const
{
  if (slot >= slots_.size()) {
    return fail(vm_errors::UNKNOWN_SLOT, std::to_string(slot));
  }
  if (slots_.type(slot) == ValueType::string ||
      slots_.type(slot) == ValueType::color) {
    return fail(vm_errors::TYPE_MISMATCH, "slot " + std::to_string(slot));
  }
  return slots_.number(representative_[slot]);
}

Result<std::uint32_t> Machine::color(std::uint32_t slot) const
{
  if (slot >= slots_.size()) {
    return fail(vm_errors::UNKNOWN_SLOT, std::to_string(slot));
  }
  if (slots_.type(slot) != ValueType::color) {
    return fail(vm_errors::TYPE_MISMATCH, "slot " + std::to_string(slot));
  }
  return static_cast<std::uint32_t>(slots_.number(representative_[slot]));
}

Result<std::string_view> Machine::text(std::uint32_t slot) const
{
  if (slot >= slots_.size()) {
    return fail(vm_errors::UNKNOWN_SLOT, std::to_string(slot));
  }
  if (slots_.type(slot) != ValueType::string) {
    return fail(vm_errors::TYPE_MISMATCH, "slot " + std::to_string(slot));
  }
  return std::string_view{slots_.text(representative_[slot])};
}

std::size_t Machine::slotCount() const noexcept
{
  return slots_.size();
}

std::size_t Machine::cellCount() const noexcept
{
  return slotOfCell_.size();
}

std::size_t Machine::liveBytes() const noexcept
{
  return graph_->liveBytes() + slots_.liveBytes() +
         representative_.capacity() * sizeof(std::uint32_t) +
         cellOfSlot_.capacity() * sizeof(reactive::CellId) +
         slotOfCell_.capacity() * sizeof(std::uint32_t) +
         initialOrder_.capacity() * sizeof(reactive::BindingIndex) +
         changed_.capacity() * sizeof(std::uint32_t) +
         program_.code.capacity() * sizeof(Instruction);
}
}
