#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/reactive/reactive-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace
{
using nacar::reactive::CellId;
using nacar::reactive::CellKind;
using nacar::reactive::GraphBuilder;
using nacar::runtime_errors::CYCLE;
using nacar::runtime_errors::EDGE_INTO_SOURCE;
using nacar::runtime_errors::UNKNOWN_CELL;

std::vector<std::uint32_t> listOf(std::span<const std::uint32_t> positions)
{
  return {positions.begin(), positions.end()};
}
}

TEST_CASE("Freezing an empty builder gives a graph with no cells")
{
  const auto frozen = GraphBuilder{}.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->cellCount() == 0);
}

TEST_CASE("Sources come first in the order, and a derived cell comes after its "
          "inputs")
{
  auto builder = GraphBuilder{};
  const auto first = builder.addSource();
  const auto second = builder.addSource();
  const auto middle = builder.addDerived(7);
  const auto top = builder.addDerived(8);
  builder.addEdge(first, middle);
  builder.addEdge(second, middle);
  builder.addEdge(middle, top);

  const auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->kind(first) == CellKind::source);
  CHECK(frozen->sourceCount() == 2);
  CHECK(frozen->position(first) < 2);
  CHECK(frozen->position(second) < 2);
  CHECK(frozen->kind(middle) == CellKind::derived);
  CHECK(frozen->position(first) < frozen->position(middle));
  CHECK(frozen->position(second) < frozen->position(middle));
  CHECK(frozen->position(middle) < frozen->position(top));
  CHECK(frozen->binding(middle) == 7);
  CHECK(frozen->binding(top) == 8);
}

TEST_CASE(
    "A derived cell comes after its deepest input, not after the first one "
    "it reads")
{
  auto builder = GraphBuilder{};
  const auto source = builder.addSource();
  const auto first = builder.addDerived(0);
  const auto second = builder.addDerived(1);
  const auto third = builder.addDerived(2);
  const auto join = builder.addDerived(3);
  builder.addEdge(source, first);
  builder.addEdge(first, second);
  builder.addEdge(second, third);
  builder.addEdge(source, join);
  builder.addEdge(third, join);

  const auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->position(third) == 3);
  CHECK(frozen->position(join) == 4);
}

TEST_CASE("A derived cell with no inputs comes first among the derived cells")
{
  auto builder = GraphBuilder{};
  const auto constant = builder.addDerived(0);

  const auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->kind(constant) == CellKind::derived);
  CHECK(frozen->sourceCount() == 0);
  CHECK(frozen->position(constant) == 0);
}

TEST_CASE("Inputs and dependents are listed as compressed adjacency in edge "
          "insertion order")
{
  auto builder = GraphBuilder{};
  const auto first = builder.addSource();
  const auto second = builder.addSource();
  const auto sum = builder.addDerived(0);
  const auto copy = builder.addDerived(1);
  builder.addEdge(first, sum);
  builder.addEdge(second, sum);
  builder.addEdge(first, copy);

  const auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  const auto at = [&frozen](CellId cell) { return frozen->position(cell); };
  CHECK(listOf(frozen->inputs(at(sum))) ==
        std::vector<std::uint32_t>{at(first), at(second)});
  CHECK(listOf(frozen->inputs(at(copy))) ==
        std::vector<std::uint32_t>{at(first)});
  CHECK(listOf(frozen->inputs(at(first))).empty());
  CHECK(listOf(frozen->dependents(at(first))) ==
        std::vector<std::uint32_t>{at(sum), at(copy)});
  CHECK(listOf(frozen->dependents(at(second))) ==
        std::vector<std::uint32_t>{at(sum)});
  CHECK(listOf(frozen->dependents(at(sum))).empty());
}

TEST_CASE("Two derived cells that read each other form a cycle")
{
  auto builder = GraphBuilder{};
  const auto source = builder.addSource();
  const auto left = builder.addDerived(0);
  const auto right = builder.addDerived(1);
  builder.addEdge(source, left);
  builder.addEdge(left, right);
  builder.addEdge(right, left);

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), CYCLE));
}

TEST_CASE("A derived cell that reads itself is a cycle")
{
  auto builder = GraphBuilder{};
  const auto cell = builder.addDerived(0);
  builder.addEdge(cell, cell);

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), CYCLE));
}

TEST_CASE("A cycle is found even when another cell hangs off it")
{
  auto builder = GraphBuilder{};
  const auto source = builder.addSource();
  const auto head = builder.addDerived(0);
  const auto middle = builder.addDerived(1);
  const auto tail = builder.addDerived(2);
  const auto leaf = builder.addDerived(3);
  builder.addEdge(source, head);
  builder.addEdge(head, middle);
  builder.addEdge(middle, tail);
  builder.addEdge(tail, middle);
  builder.addEdge(tail, leaf);

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), CYCLE));
}

TEST_CASE("An edge from an unknown cell is rejected with runtime.unknown-cell")
{
  auto builder = GraphBuilder{};
  const auto cell = builder.addDerived(0);
  builder.addEdge(CellId{99}, cell);

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), UNKNOWN_CELL));
  CHECK(frozen.error().definition->code ==
        std::string_view{"runtime.unknown-cell"});
}

TEST_CASE("An edge to an unknown cell is rejected with runtime.unknown-cell")
{
  auto builder = GraphBuilder{};
  const auto source = builder.addSource();
  builder.addEdge(source, CellId{5});

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), UNKNOWN_CELL));
}

TEST_CASE("An edge from the cell just past the last one is rejected with "
          "runtime.unknown-cell")
{
  auto builder = GraphBuilder{};
  const auto source = builder.addSource();
  const auto cell = builder.addDerived(0);
  builder.addEdge(source, cell);
  builder.addEdge(CellId{2}, cell);

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), UNKNOWN_CELL));
}

TEST_CASE("An edge into a source is rejected with runtime.edge-into-source")
{
  auto builder = GraphBuilder{};
  const auto first = builder.addSource();
  const auto second = builder.addSource();
  builder.addEdge(first, second);

  const auto frozen = builder.freeze();
  REQUIRE_FALSE(frozen.has_value());
  CHECK(nacar::is(frozen.error(), EDGE_INTO_SOURCE));
}

TEST_CASE("The error catalog gives each build rule its own code")
{
  CHECK(CYCLE.code == std::string_view{"runtime.cycle"});
  CHECK(UNKNOWN_CELL.code == std::string_view{"runtime.unknown-cell"});
  CHECK(EDGE_INTO_SOURCE.code == std::string_view{"runtime.edge-into-source"});
  const auto cycle =
      nacar::Error{.definition = &CYCLE, .detail = {}, .fields = {}};
  CHECK_FALSE(nacar::is(cycle, UNKNOWN_CELL));
}

TEST_CASE(
    "A frozen graph reports more live bytes when it has more cells and edges")
{
  auto smallBuilder = GraphBuilder{};
  smallBuilder.addSource();
  const auto smallGraph = smallBuilder.freeze();

  auto largeBuilder = GraphBuilder{};
  const auto root = largeBuilder.addSource();
  for (auto index = 0U; index < 100U; ++index) {
    largeBuilder.addEdge(root, largeBuilder.addDerived(index));
  }
  const auto largeGraph = largeBuilder.freeze();

  REQUIRE(smallGraph.has_value());
  REQUIRE(largeGraph.has_value());
  CHECK(largeGraph->liveBytes() > smallGraph->liveBytes());
}

TEST_CASE("A derived cell comes after a deeper input even when its shallower "
          "input is the last one freeze reads")
{
  auto builder = GraphBuilder{};
  const auto join = builder.addDerived(0);
  const auto deep = builder.addDerived(1);
  const auto source = builder.addSource();
  builder.addEdge(deep, join);
  builder.addEdge(source, join);

  const auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->position(source) == 0);
  CHECK(frozen->position(deep) == 1);
  CHECK(frozen->position(join) == 2);
}
