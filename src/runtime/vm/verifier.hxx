#pragma once

#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/frozen-graph.hxx"
#include "runtime/vm/program.hxx"

#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::vm
{
inline constexpr reactive::CellId NO_CELL =
    std::numeric_limits<reactive::CellId>::max();

struct VerifiedGraph
{
  reactive::FrozenGraph graph;
  std::vector<reactive::CellId> cellOfSlot;
};

Result<VerifiedGraph> verifyProgram(const Program& program);
}
