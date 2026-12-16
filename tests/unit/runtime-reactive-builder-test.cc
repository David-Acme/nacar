#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/reactive/reactive-errors.hxx"

#include <catch2/catch_test_macros.hpp>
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

std::vector<CellId> listOf(std::span<const CellId> cells)
{
  return {cells.begin(), cells.end()};
}
}

TEST_CASE("Freezing an empty builder gives a graph with no cells")
{
  const auto frozen = GraphBuilder{}.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->cellCount() == 0);
}

TEST_CASE("A source has level zero and a derived cell sits one level above its "
          "deepest input")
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
  CHECK(frozen->level(first) == 0);
  CHECK(frozen->level(second) == 0);
  CHECK(frozen->kind(middle) == CellKind::derived);
  CHECK(frozen->level(middle) == 1);
  CHECK(frozen->level(top) == 2);
  CHECK(frozen->binding(middle) == 7);
  CHECK(frozen->binding(top) == 8);
}

TEST_CASE("A derived cell takes the level of its deepest input, not of the "
          "first one it reads")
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
  CHECK(frozen->level(third) == 3);
  CHECK(frozen->level(join) == 4);
}

TEST_CASE("A derived cell with no inputs has level one")
{
  auto builder = GraphBuilder{};
  const auto constant = builder.addDerived(0);

  const auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  CHECK(frozen->level(constant) == 1);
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
  CHECK(listOf(frozen->inputs(sum)) == std::vector<CellId>{first, second});
  CHECK(listOf(frozen->inputs(copy)) == std::vector<CellId>{first});
  CHECK(listOf(frozen->inputs(first)).empty());
  CHECK(listOf(frozen->dependents(first)) == std::vector<CellId>{sum, copy});
  CHECK(listOf(frozen->dependents(second)) == std::vector<CellId>{sum});
  CHECK(listOf(frozen->dependents(sum)).empty());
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
