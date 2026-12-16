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
  Result<void> begin();
  Result<void> write(CellId source);
  Result<void> read(CellId cell);
  Result<std::span<const CellId>> commit();

  std::size_t liveBytes() const noexcept;

private:
  void markStale(CellId cell);
  void addNeeded(CellId cell);
  void settle(std::span<const CellId> roots);
  bool isSet(CellId cell, std::uint8_t flag) const;
  void setFlag(CellId cell, std::uint8_t flag);
  void clearFlag(CellId cell, std::uint8_t flag);

  FrozenGraph frozen_;
  Evaluator& evaluator_;
  std::vector<std::uint8_t> flags_;
  std::vector<std::uint64_t> changedAt_;
  std::vector<CellId> observed_;
  std::vector<CellId> work_;
  std::vector<CellId> needed_;
  std::vector<CellId> changed_;
  std::uint64_t transaction_ = 0;
  bool open_ = false;
  bool pending_ = false;
  bool derivedRead_ = false;
};
}
