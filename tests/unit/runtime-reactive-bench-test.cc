#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/reactive/graph.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <nacar/test/seeded-random.hxx>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::reactive::BindingIndex;
using nacar::reactive::CellId;
using nacar::reactive::Evaluator;
using nacar::reactive::Graph;
using nacar::reactive::GraphBuilder;
using nacar::test::SeededRandom;

constexpr auto BENCH_SEED = std::uint64_t{20261611};
constexpr auto SOURCE_COUNT = std::size_t{100};
constexpr auto DERIVED_COUNT = std::size_t{10000};
constexpr auto INPUTS_PER_CELL = std::size_t{3};
constexpr auto COMMITS_PER_RUN = std::size_t{200};
constexpr auto RUNS = std::size_t{5};
constexpr auto MODULUS = std::int64_t{1009};

class BenchEvaluator final : public Evaluator
{
public:
  BenchEvaluator(std::vector<std::vector<CellId>> inputs,
                 std::vector<std::int64_t> salts,
                 std::vector<std::int64_t> values)
      : inputs_{std::move(inputs)}, salts_{std::move(salts)},
        values_{std::move(values)}
  {
  }

  bool evaluate(BindingIndex binding) override
  {
    ++evaluations_;
    const auto cell = static_cast<CellId>(SOURCE_COUNT + binding);
    auto sum = salts_[binding];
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

  std::size_t evaluations() const { return evaluations_; }

private:
  std::vector<std::vector<CellId>> inputs_;
  std::vector<std::int64_t> salts_;
  std::vector<std::int64_t> values_;
  std::size_t evaluations_ = 0;
};
}

TEST_CASE("Ten thousand derived cells with three inputs each: one source write "
          "and commit",
          "[.bench]")
{
  auto random = SeededRandom{BENCH_SEED};
  auto builder = GraphBuilder{};
  auto inputs = std::vector<std::vector<CellId>>(DERIVED_COUNT);
  auto salts = std::vector<std::int64_t>(DERIVED_COUNT, 0);
  auto values = std::vector<std::int64_t>(SOURCE_COUNT + DERIVED_COUNT, 0);
  for (auto source = std::size_t{0}; source < SOURCE_COUNT; ++source) {
    static_cast<void>(builder.addSource());
    values[source] = random.between(0, MODULUS - 1);
  }
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    const auto cell = static_cast<CellId>(SOURCE_COUNT + index);
    static_cast<void>(builder.addDerived(static_cast<BindingIndex>(index)));
    salts[index] = random.between(0, MODULUS - 1);
    for (auto input = std::size_t{0}; input < INPUTS_PER_CELL; ++input) {
      const auto source = static_cast<CellId>(random.below(cell));
      inputs[index].push_back(source);
      builder.addEdge(source, cell);
    }
  }
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    auto sum = salts[index];
    for (const auto input : inputs[index]) {
      sum += values[input];
    }
    values[SOURCE_COUNT + index] = sum % MODULUS;
  }

  auto evaluator = BenchEvaluator{inputs, salts, values};
  auto frozen = builder.freeze();
  REQUIRE(frozen.has_value());
  const auto cellCount = frozen->cellCount();
  auto graph = Graph{std::move(*frozen), evaluator};
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    REQUIRE(
        graph.observe(static_cast<CellId>(SOURCE_COUNT + index)).has_value());
  }

  auto runMedians = std::vector<double>{};
  for (auto run = std::size_t{0}; run < RUNS; ++run) {
    const auto start = std::chrono::steady_clock::now();
    for (auto commit = std::size_t{0}; commit < COMMITS_PER_RUN; ++commit) {
      REQUIRE(graph.begin().has_value());
      auto& storage = evaluator.values();
      const auto source = static_cast<CellId>(random.below(SOURCE_COUNT));
      storage[source] =
          (storage[source] + 1 + random.between(0, MODULUS - 2)) % MODULUS;
      REQUIRE(graph.write(source).has_value());
      REQUIRE(graph.commit().has_value());
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    runMedians.push_back(
        static_cast<double>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed)
                .count()) /
        static_cast<double>(COMMITS_PER_RUN));
  }
  std::ranges::sort(runMedians);
  WARN("evaluations per commit: " +
       std::to_string(static_cast<double>(evaluator.evaluations()) /
                      static_cast<double>(RUNS * COMMITS_PER_RUN)));
  WARN("ns per write and commit, median of runs: " +
       std::to_string(runMedians[RUNS / 2]));
  WARN("live bytes per cell: " +
       std::to_string(static_cast<double>(graph.liveBytes()) /
                      static_cast<double>(cellCount)));
}
