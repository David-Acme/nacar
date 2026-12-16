#include "runtime/reactive/graph.hxx"

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"
#include "runtime/reactive/reactive-errors.hxx"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <utility>
#include <vector>

namespace nacar::reactive
{
namespace
{
constexpr auto BITS_PER_WORD = std::size_t{64};

bool isSet(const std::vector<std::uint64_t>& bits, std::uint32_t position)
{
  return ((bits[position / BITS_PER_WORD] >> (position % BITS_PER_WORD)) &
          std::uint64_t{1}) != 0;
}

void setBit(std::vector<std::uint64_t>& bits, std::uint32_t position)
{
  bits[position / BITS_PER_WORD] |= std::uint64_t{1}
                                    << (position % BITS_PER_WORD);
}

void clearBit(std::vector<std::uint64_t>& bits, std::uint32_t position)
{
  bits[position / BITS_PER_WORD] &=
      ~(std::uint64_t{1} << (position % BITS_PER_WORD));
}
}

Graph::Graph(FrozenGraph frozen, Evaluator& evaluator)
    : frozen_{std::move(frozen)}, evaluator_{evaluator}
{
  const auto words = (frozen_.cellCount() + BITS_PER_WORD - 1) / BITS_PER_WORD;
  dirty_.assign(words, 0);
  needed_.assign(words, 0);
  observed_.assign(words, 0);
  scratch_.assign(words, 0);
  written_.assign(words, 0);
  work_.reserve(frozen_.cellCount());
  writes_.reserve(frozen_.sourceCount());
  changed_.reserve(frozen_.cellCount());
}

void Graph::observeAll()
{
  for (auto cell = CellId{0}; cell < frozen_.cellCount(); ++cell) {
    observePosition(frozen_.position(cell));
  }
}

Result<void> Graph::observe(CellId cell)
{
  if (cell >= frozen_.cellCount()) {
    return fail(runtime_errors::UNKNOWN_CELL);
  }
  observePosition(frozen_.position(cell));
  return {};
}

void Graph::observePosition(std::uint32_t position)
{
  if (isSet(observed_, position)) {
    return;
  }
  setBit(observed_, position);
  markNeeded(position);
}

Result<void> Graph::begin()
{
  if (open_) {
    return fail(runtime_errors::TRANSACTION_OPEN);
  }
  open_ = true;
  changed_.clear();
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
  const auto position = frozen_.position(source);
  if (position >= frozen_.sourceCount()) {
    return fail(runtime_errors::NOT_A_SOURCE);
  }
  if (derivedRead_) {
    return fail(runtime_errors::WRITE_AFTER_READ);
  }
  if (!isSet(written_, position)) {
    setBit(written_, position);
    writes_.push_back(position);
  }
  setBit(dirty_, position);
  if (isSet(needed_, position)) {
    pending_ = true;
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
  const auto position = frozen_.position(cell);
  if (position < frozen_.sourceCount()) {
    return {};
  }
  derivedRead_ = true;
  work_.clear();
  setBit(scratch_, position);
  work_.push_back(position);
  while (!work_.empty()) {
    const auto current = work_.back();
    work_.pop_back();
    for (const auto input : frozen_.inputs(current)) {
      if (!isSet(scratch_, input)) {
        setBit(scratch_, input);
        work_.push_back(input);
      }
    }
  }
  settle(scratch_);
  std::ranges::fill(scratch_, std::uint64_t{0});
  return {};
}

Result<std::span<const CellId>> Graph::commit()
{
  if (!open_) {
    return fail(runtime_errors::NO_TRANSACTION);
  }
  if (pending_) {
    settle(needed_);
    pending_ = false;
  }
  for (const auto position : writes_) {
    clearBit(written_, position);
  }
  writes_.clear();
  open_ = false;
  derivedRead_ = false;
  return std::span<const CellId>{changed_};
}

std::size_t Graph::liveBytes() const noexcept
{
  return frozen_.liveBytes() +
         (dirty_.capacity() + needed_.capacity() + observed_.capacity() +
          scratch_.capacity() + written_.capacity()) *
             sizeof(std::uint64_t) +
         work_.capacity() * sizeof(std::uint32_t) +
         writes_.capacity() * sizeof(std::uint32_t) +
         changed_.capacity() * sizeof(CellId);
}

void Graph::markNeeded(std::uint32_t position)
{
  if (isSet(needed_, position)) {
    return;
  }
  setBit(needed_, position);
  if (isSet(dirty_, position)) {
    pending_ = true;
  }
  work_.clear();
  work_.push_back(position);
  while (!work_.empty()) {
    const auto current = work_.back();
    work_.pop_back();
    for (const auto input : frozen_.inputs(current)) {
      if (!isSet(needed_, input)) {
        setBit(needed_, input);
        if (isSet(dirty_, input)) {
          pending_ = true;
        }
        work_.push_back(input);
      }
    }
  }
}

void Graph::markDependents(std::uint32_t position)
{
  for (const auto dependent : frozen_.dependents(position)) {
    setBit(dirty_, dependent);
    if (isSet(needed_, dependent)) {
      pending_ = true;
    }
  }
}

void Graph::process(std::uint32_t position)
{
  if (position < frozen_.sourceCount()) {
    if (isSet(observed_, position) && isSet(written_, position)) {
      changed_.push_back(frozen_.cell(position));
    }
  }
  else {
    if (!evaluator_.evaluate(frozen_.binding(position))) {
      return;
    }
    if (isSet(observed_, position)) {
      changed_.push_back(frozen_.cell(position));
    }
  }
  markDependents(position);
}

void Graph::settle(const Bits& mask)
{
  for (auto word = std::size_t{0}; word < mask.size(); ++word) {
    for (auto bits = dirty_[word] & mask[word]; bits != 0;
         bits = dirty_[word] & mask[word]) {
      const auto position = static_cast<std::uint32_t>(
          word * BITS_PER_WORD +
          static_cast<std::size_t>(std::countr_zero(bits)));
      clearBit(dirty_, position);
      process(position);
    }
  }
}
}
