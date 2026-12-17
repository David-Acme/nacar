#include "allocation-counter.hxx"
#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/reactive/graph.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
using nacar::reactive::BindingIndex;
using nacar::reactive::CellId;
using nacar::reactive::Evaluator;
using nacar::reactive::Graph;
using nacar::reactive::GraphBuilder;

constexpr auto SOURCE_COUNT = std::size_t{8};
constexpr auto DERIVED_COUNT = std::size_t{256};
constexpr auto INPUTS_PER_DERIVED = std::size_t{3};
constexpr auto MODULUS = std::int64_t{5};
constexpr auto CYCLES = std::size_t{500};

class SumEvaluator final : public Evaluator
{
public:
  SumEvaluator(std::vector<std::vector<CellId>> inputs,
               std::vector<std::int64_t> values)
      : inputs_{std::move(inputs)}, values_{std::move(values)}
  {
  }

  bool evaluate(BindingIndex binding) override
  {
    const auto cell = static_cast<CellId>(SOURCE_COUNT + binding);
    auto sum = std::int64_t{0};
    for (const auto input : inputs_[binding]) {
      sum += values_[input];
    }
    const auto next = sum % MODULUS;
    if (next == values_[cell]) {
      return false;
    }
    values_[cell] = next;
    return true;
  }

  std::vector<std::int64_t>& values() { return values_; }

private:
  std::vector<std::vector<CellId>> inputs_;
  std::vector<std::int64_t> values_;
};
}

TEST_CASE(
    "write, read and commit cycles allocate nothing after the graph is built")
{
  auto builder = GraphBuilder{};
  for (auto source = std::size_t{0}; source < SOURCE_COUNT; ++source) {
    static_cast<void>(builder.addSource());
  }
  auto inputs = std::vector<std::vector<CellId>>(DERIVED_COUNT);
  auto values = std::vector<std::int64_t>(SOURCE_COUNT + DERIVED_COUNT, 1);
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    const auto cell = static_cast<CellId>(SOURCE_COUNT + index);
    static_cast<void>(builder.addDerived(static_cast<BindingIndex>(index)));
    for (auto step = std::size_t{0}; step < INPUTS_PER_DERIVED; ++step) {
      const auto input =
          static_cast<CellId>((index * 7 + step * 13) % (SOURCE_COUNT + index));
      inputs[index].push_back(input);
      builder.addEdge(input, cell);
    }
  }
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    auto sum = std::int64_t{0};
    for (const auto input : inputs[index]) {
      sum += values[input];
    }
    values[SOURCE_COUNT + index] = sum % MODULUS;
  }

  auto evaluator = SumEvaluator{inputs, values};
  auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  auto graph = Graph{std::move(*frozen), evaluator};
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    REQUIRE(
        graph.observe(static_cast<CellId>(SOURCE_COUNT + index)).has_value());
  }

  const auto cycle = [&graph, &evaluator](std::size_t step) {
    const auto source = static_cast<CellId>(step % SOURCE_COUNT);
    const auto derived =
        static_cast<CellId>(SOURCE_COUNT + step % DERIVED_COUNT);
    auto failures = std::size_t{0};
    if (!graph.begin().has_value()) {
      ++failures;
    }
    evaluator.values()[source] = (evaluator.values()[source] + 1) % MODULUS;
    if (!graph.write(source).has_value()) {
      ++failures;
    }
    if (!graph.read(derived).has_value()) {
      ++failures;
    }
    if (!graph.commit().has_value()) {
      ++failures;
    }
    if (!graph.begin().has_value()) {
      ++failures;
    }
    if (!graph.commit().has_value()) {
      ++failures;
    }
    return failures;
  };
  CHECK(cycle(0) == 0);

  const auto before = nacar::test::allocationCount();
  auto failures = std::size_t{0};
  for (auto step = std::size_t{1}; step <= CYCLES; ++step) {
    failures += cycle(step);
  }
  const auto allocated = nacar::test::allocationCount() - before;

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE("the allocation counter linked into this test sees a heap allocation")
{
  const auto before = nacar::test::allocationCount();
  const auto grown = std::vector<std::int64_t>(64, 1);
  const std::int64_t* volatile sink = grown.data();

  CHECK(sink != nullptr);
  CHECK(nacar::test::allocationCount() > before);
}
