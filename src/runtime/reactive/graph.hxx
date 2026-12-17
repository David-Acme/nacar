#pragma once

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <vector>

namespace nacar::reactive
{
class Evaluator
{
public:
  virtual ~Evaluator() = default;
  virtual bool evaluate(BindingIndex binding) = 0;
};

class Graph
{
public:
  Graph(FrozenGraph frozen, Evaluator& evaluator);

  Result<void> observe(CellId cell);
  void observeAll();
  Result<void> begin();
  Result<void> write(CellId source);
  Result<void> read(CellId cell);
  Result<std::span<const CellId>> commit();

  std::size_t liveBytes() const noexcept;

private:
  using Bits = std::vector<std::uint64_t>;

  void observePosition(std::uint32_t position);
  void markNeeded(std::uint32_t position);
  void markDependents(std::uint32_t position);
  void process(std::uint32_t position);
  void settle(const Bits& mask);

  FrozenGraph frozen_;
  Evaluator& evaluator_;
  Bits dirty_;
  Bits needed_;
  Bits observed_;
  Bits scratch_;
  Bits written_;
  std::vector<std::uint32_t> work_;
  std::vector<std::uint32_t> writes_;
  std::vector<CellId> changed_;
  bool open_ = false;
  bool pending_ = false;
  bool derivedRead_ = false;
};
}
