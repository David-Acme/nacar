#pragma once

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"

#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::reactive
{
class GraphBuilder
{
public:
  CellId addSource();
  CellId addDerived(BindingIndex binding);
  void addEdge(CellId from, CellId to);
  Result<FrozenGraph> freeze() const;

private:
  struct Edge
  {
    CellId from = 0;
    CellId to = 0;
  };

  std::vector<CellKind> kinds_;
  std::vector<BindingIndex> bindings_;
  std::vector<Edge> edges_;
};
}
