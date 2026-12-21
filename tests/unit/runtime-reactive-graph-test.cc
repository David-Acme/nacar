#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/reactive/graph.hxx"
#include "runtime/reactive/reactive-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <utility>
#include <vector>

namespace
{
using nacar::reactive::BindingIndex;
using nacar::reactive::CellId;
using nacar::reactive::Evaluator;
using nacar::reactive::Graph;
using nacar::reactive::GraphBuilder;
using nacar::runtime_errors::NO_TRANSACTION;
using nacar::runtime_errors::NOT_A_SOURCE;
using nacar::runtime_errors::TRANSACTION_OPEN;
using nacar::runtime_errors::UNKNOWN_CELL;
using nacar::runtime_errors::WRITE_AFTER_READ;

using Rule = std::function<std::int64_t(const std::vector<std::int64_t>&)>;

class Net final : public Evaluator
{
public:
  CellId source(std::int64_t initial)
  {
    const auto cell = builder_.addSource();
    values_.push_back(initial);
    evaluations_.push_back(0);
    return cell;
  }

  CellId derived(const std::vector<CellId>& inputs, Rule rule)
  {
    const auto binding = static_cast<BindingIndex>(rules_.size());
    const auto cell = builder_.addDerived(binding);
    for (const auto input : inputs) {
      builder_.addEdge(input, cell);
    }
    rules_.push_back(std::move(rule));
    bindingCells_.push_back(cell);
    values_.push_back(0);
    values_[cell] = rules_.back()(values_);
    evaluations_.push_back(0);
    return cell;
  }

  bool evaluate(BindingIndex binding) override
  {
    const auto cell = bindingCells_[binding];
    ++evaluations_[cell];
    order_.push_back(cell);
    const auto next = rules_[binding](values_);
    if (next == values_[cell]) {
      return false;
    }
    values_[cell] = next;
    return true;
  }

  GraphBuilder& builder() { return builder_; }

  void assign(CellId cell, std::int64_t value) { values_[cell] = value; }

  std::int64_t value(CellId cell) const { return values_[cell]; }

  std::size_t evaluations(CellId cell) const { return evaluations_[cell]; }

  const std::vector<CellId>& order() const { return order_; }

private:
  GraphBuilder builder_;
  std::vector<Rule> rules_;
  std::vector<CellId> bindingCells_;
  std::vector<std::int64_t> values_;
  std::vector<std::size_t> evaluations_;
  std::vector<CellId> order_;
};

Graph graphOf(Net& net)
{
  auto frozen = net.builder().freeze();
  REQUIRE(frozen.has_value());
  return Graph{std::move(*frozen), net};
}

std::vector<CellId> commitOf(Graph& graph)
{
  auto result = graph.commit();
  REQUIRE(result.has_value());
  const auto changed = *result;
  return {changed.begin(), changed.end()};
}
}

TEST_CASE("A write evaluates the observed cell that reads it")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto doubled = net.derived({source}, [source](const auto& values) {
    return values[source] * 2;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(doubled).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 4);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{doubled});
  CHECK(net.value(doubled) == 8);
  CHECK(net.evaluations(doubled) == 1);
}

TEST_CASE("A diamond evaluates its join once, after both of its inputs")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto left = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto right = net.derived({source}, [source](const auto& values) {
    return values[source] * 2;
  });
  const auto join =
      net.derived({left, right}, [left, right](const auto& values) {
        return values[left] + values[right];
      });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(join).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 3);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{join});
  CHECK(net.value(join) == 10);
  CHECK(net.evaluations(join) == 1);
  CHECK(net.evaluations(left) == 1);
  CHECK(net.evaluations(right) == 1);
  REQUIRE(net.order().size() == 3);
  CHECK(net.order().back() == join);
}

TEST_CASE("A chain is evaluated from its sources upward in one commit")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto first = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto second = net.derived({first}, [first](const auto& values) {
    return values[first] + 1;
  });
  const auto third = net.derived({second}, [second](const auto& values) {
    return values[second] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(third).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 10);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{third});
  CHECK(net.value(third) == 13);
  CHECK(net.order() == std::vector<CellId>{first, second, third});
}

TEST_CASE("An equal re-evaluation stops propagation to its dependents")
{
  auto net = Net{};
  const auto source = net.source(2);
  const auto half = net.derived({source}, [source](const auto& values) {
    return values[source] / 2;
  });
  const auto next = net.derived({half}, [half](const auto& values) {
    return values[half] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(next).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 3);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(half) == 1);
  CHECK(net.evaluations(next) == 0);
  CHECK(net.value(next) == 2);
}

TEST_CASE("A commit with no writes evaluates no cell and returns no cell")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto hidden = net.derived({source}, [source](const auto& values) {
    return values[source] + 2;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(next).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{next});
  CHECK(net.evaluations(hidden) == 0);

  REQUIRE(graph.begin().has_value());
  CHECK(commitOf(graph).empty());
  CHECK(net.order() == std::vector<CellId>{next});
  CHECK(net.evaluations(hidden) == 0);
  CHECK(net.evaluations(next) == 1);
}

TEST_CASE("A dirty cell that nothing observes is never evaluated at commit")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto hidden = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(hidden) == 0);
}

TEST_CASE(
    "A dirty cell that nothing observes is evaluated when a read asks for it")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto hidden = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  REQUIRE(graph.read(hidden).has_value());
  CHECK(net.value(hidden) == 3);
  CHECK(net.evaluations(hidden) == 1);
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(hidden) == 1);
}

TEST_CASE("An unobserved input of an observed cell is evaluated when the "
          "commit needs it")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto middle = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto top = net.derived({middle}, [middle](const auto& values) {
    return values[middle] * 10;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(top).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{top});
  CHECK(net.value(top) == 30);
  CHECK(net.evaluations(middle) == 1);
}

TEST_CASE("A commit returns only the observed cells whose value changed in its "
          "transaction")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto moving = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto steady = net.derived({source}, [source](const auto& values) {
    return values[source] / 10;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(moving).has_value());
  REQUIRE(graph.observe(steady).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{moving});
  CHECK(net.evaluations(steady) == 1);
}

TEST_CASE("An observed source is returned by the commit of the transaction "
          "that writes it")
{
  auto net = Net{};
  const auto source = net.source(1);
  auto graph = graphOf(net);

  REQUIRE(graph.observe(source).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 9);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{source});
}

TEST_CASE("Observing a cell twice reports it once")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(next).has_value());
  REQUIRE(graph.observe(next).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{next});
}

TEST_CASE(
    "A stale cell observed after its writes is evaluated by the next commit")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto late = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(late) == 0);

  REQUIRE(graph.observe(late).has_value());
  REQUIRE(graph.begin().has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{late});
  CHECK(net.value(late) == 3);
  CHECK(net.evaluations(late) == 1);
}

TEST_CASE("A read inside a transaction returns the value after the writes made "
          "so far")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 5);
  REQUIRE(graph.write(source).has_value());
  REQUIRE(graph.read(next).has_value());
  CHECK(net.value(next) == 6);
  CHECK(net.evaluations(next) == 1);
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(next) == 1);
}

TEST_CASE("A write after a derived read in the same transaction is refused")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 5);
  REQUIRE(graph.write(source).has_value());
  REQUIRE(graph.read(next).has_value());
  net.assign(source, 7);
  const auto refused = graph.write(source);
  REQUIRE_FALSE(refused.has_value());
  CHECK(nacar::is(refused.error(), WRITE_AFTER_READ));
  CHECK(net.evaluations(next) == 1);
}

TEST_CASE(
    "A read of a source does not stop later writes in the same transaction")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(next).has_value());
  REQUIRE(graph.begin().has_value());
  REQUIRE(graph.read(source).has_value());
  net.assign(source, 4);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{next});
  CHECK(net.value(next) == 5);
}

TEST_CASE("A commit ends the transaction, so the next write needs a new begin")
{
  auto net = Net{};
  const auto source = net.source(1);
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  static_cast<void>(commitOf(graph));
  const auto refused = graph.write(source);
  REQUIRE_FALSE(refused.has_value());
  CHECK(nacar::is(refused.error(), NO_TRANSACTION));
}

TEST_CASE("A write, a read and a commit outside a transaction are refused with "
          "runtime.no-transaction")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  const auto written = graph.write(source);
  REQUIRE_FALSE(written.has_value());
  CHECK(nacar::is(written.error(), NO_TRANSACTION));
  const auto read = graph.read(next);
  REQUIRE_FALSE(read.has_value());
  CHECK(nacar::is(read.error(), NO_TRANSACTION));
  const auto committed = graph.commit();
  REQUIRE_FALSE(committed.has_value());
  CHECK(nacar::is(committed.error(), NO_TRANSACTION));
}

TEST_CASE("Beginning a transaction while one is open is refused with "
          "runtime.transaction-open")
{
  auto net = Net{};
  net.source(1);
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  const auto second = graph.begin();
  REQUIRE_FALSE(second.has_value());
  CHECK(nacar::is(second.error(), TRANSACTION_OPEN));
}

TEST_CASE("Writing a derived cell is refused with runtime.not-a-source")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  const auto refused = graph.write(next);
  REQUIRE_FALSE(refused.has_value());
  CHECK(nacar::is(refused.error(), NOT_A_SOURCE));
}

TEST_CASE("Observing, writing or reading an unknown cell is refused with "
          "runtime.unknown-cell")
{
  auto net = Net{};
  net.source(1);
  auto graph = graphOf(net);
  const auto unknown = CellId{42};

  const auto observed = graph.observe(unknown);
  REQUIRE_FALSE(observed.has_value());
  CHECK(nacar::is(observed.error(), UNKNOWN_CELL));

  REQUIRE(graph.begin().has_value());
  const auto written = graph.write(unknown);
  REQUIRE_FALSE(written.has_value());
  CHECK(nacar::is(written.error(), UNKNOWN_CELL));
  const auto read = graph.read(unknown);
  REQUIRE_FALSE(read.has_value());
  CHECK(nacar::is(read.error(), UNKNOWN_CELL));
}

TEST_CASE("Two derived cells that read one source share its storage, so no "
          "alias feature is needed")
{
  auto net = Net{};
  const auto source = net.source(3);
  const auto first = net.derived({source}, [source](const auto& values) {
    return values[source];
  });
  const auto second = net.derived({source}, [source](const auto& values) {
    return values[source];
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(first).has_value());
  REQUIRE(graph.observe(second).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 7);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{first, second});
  CHECK(net.value(first) == 7);
  CHECK(net.value(second) == 7);
}

TEST_CASE(
    "Observing a cell does not change the live bytes, because the observed "
    "set is one bit per cell")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto next = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  auto graph = graphOf(net);

  const auto before = graph.liveBytes();
  REQUIRE(graph.observe(next).has_value());
  CHECK(graph.liveBytes() == before);
}

TEST_CASE(
    "Repeated transactions that write one source keep the live bytes unchanged")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto doubled = net.derived({source}, [source](const auto& values) {
    return values[source] * 2;
  });
  auto graph = graphOf(net);
  REQUIRE(graph.observe(doubled).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 1);
  REQUIRE(graph.write(source).has_value());
  static_cast<void>(commitOf(graph));
  const auto before = graph.liveBytes();
  for (auto step = 2; step <= 1000; ++step) {
    REQUIRE(graph.begin().has_value());
    net.assign(source, step);
    REQUIRE(graph.write(source).has_value());
    static_cast<void>(commitOf(graph));
  }
  CHECK(graph.liveBytes() == before);
  CHECK(net.value(doubled) == 2000);
}

TEST_CASE("A settled cell is not evaluated again in a later transaction whose "
          "inputs did not change")
{
  auto net = Net{};
  const auto source = net.source(10);
  const auto middle = net.derived({source}, [source](const auto& values) {
    return values[source] / 10;
  });
  const auto last = net.derived({middle}, [middle](const auto& values) {
    return values[middle] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(last).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 25);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{last});
  CHECK(net.evaluations(last) == 1);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 26);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(middle) == 2);
  CHECK(net.evaluations(last) == 1);
}

TEST_CASE(
    "Changed observed cells come back in level order, not in the order they "
    "were observed")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto first = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto second = net.derived({first}, [first](const auto& values) {
    return values[first] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.observe(second).has_value());
  REQUIRE(graph.observe(first).has_value());
  REQUIRE(graph.begin().has_value());
  net.assign(source, 5);
  REQUIRE(graph.write(source).has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{first, second});
}

TEST_CASE("A cell that became stale before it was observed is evaluated by the "
          "next commit")
{
  auto net = Net{};
  const auto source = net.source(1);
  const auto middle = net.derived({source}, [source](const auto& values) {
    return values[source] + 1;
  });
  const auto last = net.derived({middle}, [middle](const auto& values) {
    return values[middle] + 1;
  });
  auto graph = graphOf(net);

  REQUIRE(graph.begin().has_value());
  net.assign(source, 2);
  REQUIRE(graph.write(source).has_value());
  REQUIRE(graph.read(middle).has_value());
  CHECK(commitOf(graph).empty());
  CHECK(net.evaluations(last) == 0);

  REQUIRE(graph.observe(last).has_value());
  REQUIRE(graph.begin().has_value());
  CHECK(commitOf(graph) == std::vector<CellId>{last});
  CHECK(net.value(last) == 4);
  CHECK(net.evaluations(last) == 1);
}
