#include "bench-metrics.hxx"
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
using nacar::test_support::BenchMetric;
using nacar::test_support::peakResidentBytes;
using nacar::test_support::writeBenchMetrics;

constexpr auto BENCH_SEED = std::uint64_t{20261611};
constexpr auto MODULUS = std::int64_t{1009};
constexpr auto RUNS = std::size_t{5};
constexpr auto DERIVED_COUNT = std::size_t{10000};
constexpr auto RANDOM_SOURCES = std::size_t{100};
constexpr auto RANDOM_INPUTS = std::size_t{3};
constexpr auto RANDOM_COMMITS = std::size_t{200};
constexpr auto LOCAL_SOURCES = std::size_t{500};
constexpr auto LOCAL_COMMITS = std::size_t{20000};
constexpr auto EMPTY_OPERATIONS = std::size_t{2000000};

class BenchEvaluator final : public Evaluator
{
public:
  BenchEvaluator(std::vector<std::vector<CellId>> inputs,
                 std::vector<std::int64_t> salts, std::vector<CellId> cells,
                 std::vector<std::int64_t> values)
      : inputs_{std::move(inputs)}, salts_{std::move(salts)},
        cells_{std::move(cells)}, values_{std::move(values)}
  {
  }

  bool evaluate(BindingIndex binding) override
  {
    ++evaluations_;
    const auto cell = cells_[binding];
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
  std::vector<CellId> cells_;
  std::vector<std::int64_t> values_;
  std::size_t evaluations_ = 0;
};

class RecordingEvaluator final : public Evaluator
{
public:
  RecordingEvaluator(Evaluator& inner, std::vector<std::uint8_t>& log)
      : inner_{inner}, log_{log}
  {
  }

  bool evaluate(BindingIndex binding) override
  {
    const auto changed = inner_.evaluate(binding);
    log_.push_back(changed ? 1 : 0);
    return changed;
  }

private:
  Evaluator& inner_;
  std::vector<std::uint8_t>& log_;
};

class ReplayEvaluator final : public Evaluator
{
public:
  explicit ReplayEvaluator(const std::vector<std::uint8_t>& log) : log_{log} {}

  bool evaluate(BindingIndex) override
  {
    const auto changed = cursor_ < log_.size() && log_[cursor_] != 0;
    ++cursor_;
    return changed;
  }

  std::size_t cursor() const { return cursor_; }

private:
  const std::vector<std::uint8_t>& log_;
  std::size_t cursor_ = 0;
};

struct Fixture
{
  GraphBuilder builder;
  std::vector<std::vector<CellId>> inputs;
  std::vector<std::int64_t> salts;
  std::vector<CellId> cells;
  std::vector<std::int64_t> values;
};

void computeValues(Fixture& fixture)
{
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    auto sum = fixture.salts[index];
    for (const auto input : fixture.inputs[index]) {
      sum += fixture.values[input];
    }
    fixture.values[fixture.cells[index]] = sum % MODULUS;
  }
}

Fixture randomDag()
{
  auto random = SeededRandom{BENCH_SEED};
  auto fixture = Fixture{};
  fixture.inputs.resize(DERIVED_COUNT);
  fixture.salts.assign(DERIVED_COUNT, 0);
  fixture.cells.resize(DERIVED_COUNT);
  fixture.values.assign(RANDOM_SOURCES + DERIVED_COUNT, 0);
  for (auto source = std::size_t{0}; source < RANDOM_SOURCES; ++source) {
    static_cast<void>(fixture.builder.addSource());
    fixture.values[source] = random.between(0, MODULUS - 1);
  }
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    const auto cell = static_cast<CellId>(RANDOM_SOURCES + index);
    static_cast<void>(
        fixture.builder.addDerived(static_cast<BindingIndex>(index)));
    fixture.cells[index] = cell;
    fixture.salts[index] = random.between(0, MODULUS - 1);
    for (auto input = std::size_t{0}; input < RANDOM_INPUTS; ++input) {
      const auto source = static_cast<CellId>(random.below(cell));
      fixture.inputs[index].push_back(source);
      fixture.builder.addEdge(source, cell);
    }
  }
  computeValues(fixture);
  return fixture;
}

Fixture localFanOut()
{
  auto random = SeededRandom{BENCH_SEED};
  auto fixture = Fixture{};
  fixture.inputs.resize(DERIVED_COUNT);
  fixture.salts.assign(DERIVED_COUNT, 0);
  fixture.cells.resize(DERIVED_COUNT);
  fixture.values.assign(LOCAL_SOURCES + DERIVED_COUNT, 0);
  for (auto source = std::size_t{0}; source < LOCAL_SOURCES; ++source) {
    static_cast<void>(fixture.builder.addSource());
    fixture.values[source] = random.between(0, MODULUS - 1);
  }
  for (auto index = std::size_t{0}; index < DERIVED_COUNT; ++index) {
    const auto cell = static_cast<CellId>(LOCAL_SOURCES + index);
    static_cast<void>(
        fixture.builder.addDerived(static_cast<BindingIndex>(index)));
    fixture.cells[index] = cell;
    fixture.salts[index] = random.between(0, MODULUS - 1);
    const auto source = static_cast<CellId>(index % LOCAL_SOURCES);
    fixture.inputs[index].push_back(source);
    fixture.builder.addEdge(source, cell);
  }
  computeValues(fixture);
  return fixture;
}

BenchEvaluator evaluatorFor(const Fixture& fixture)
{
  return BenchEvaluator{fixture.inputs, fixture.salts, fixture.cells,
                        fixture.values};
}

Graph observedGraph(const Fixture& fixture, Evaluator& evaluator)
{
  auto frozen = fixture.builder.freeze();
  REQUIRE(frozen.has_value());
  auto graph = Graph{std::move(*frozen), evaluator};
  for (const auto cell : fixture.cells) {
    REQUIRE(graph.observe(cell).has_value());
  }
  return graph;
}

double nanosecondsPerOperation(std::chrono::steady_clock::time_point start,
                               std::size_t operations)
{
  const auto elapsed = std::chrono::steady_clock::now() - start;
  return static_cast<double>(
             std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed)
                 .count()) /
         static_cast<double>(operations);
}

struct WriteCommitPlan
{
  Graph& graph;
  BenchEvaluator& evaluator;
  SeededRandom& random;
  std::size_t sourceCount;
  std::size_t commitsPerRun;
};

double medianWriteAndCommitNs(WriteCommitPlan plan)
{
  auto runs = std::vector<double>{};
  auto failures = std::size_t{0};
  for (auto run = std::size_t{0}; run < RUNS; ++run) {
    const auto start = std::chrono::steady_clock::now();
    for (auto commit = std::size_t{0}; commit < plan.commitsPerRun; ++commit) {
      auto& storage = plan.evaluator.values();
      const auto source =
          static_cast<CellId>(plan.random.below(plan.sourceCount));
      storage[source] =
          (storage[source] + 1 + plan.random.between(0, MODULUS - 2)) % MODULUS;
      if (!plan.graph.begin().has_value()) {
        ++failures;
      }
      if (!plan.graph.write(source).has_value()) {
        ++failures;
      }
      if (!plan.graph.commit().has_value()) {
        ++failures;
      }
    }
    runs.push_back(nanosecondsPerOperation(start, plan.commitsPerRun));
  }
  CHECK(failures == 0);
  std::ranges::sort(runs);
  return runs[RUNS / 2];
}

double medianEmptyCommitNs(Graph& graph)
{
  auto runs = std::vector<double>{};
  auto failures = std::size_t{0};
  for (auto run = std::size_t{0}; run < RUNS; ++run) {
    const auto start = std::chrono::steady_clock::now();
    for (auto operation = std::size_t{0}; operation < EMPTY_OPERATIONS;
         ++operation) {
      if (!graph.begin().has_value()) {
        ++failures;
      }
      if (!graph.commit().has_value()) {
        ++failures;
      }
    }
    runs.push_back(nanosecondsPerOperation(start, EMPTY_OPERATIONS));
  }
  CHECK(failures == 0);
  std::ranges::sort(runs);
  return runs[RUNS / 2];
}
}

TEST_CASE(
    "Benchmark: ten thousand random derived cells, three inputs each, one "
    "source write per commit",
    "[.bench]")
{
  const auto fixture = randomDag();
  auto evaluator = evaluatorFor(fixture);
  auto graph = observedGraph(fixture, evaluator);
  auto random = SeededRandom{BENCH_SEED + 1};
  const auto withEvaluator =
      medianWriteAndCommitNs(WriteCommitPlan{.graph = graph,
                                             .evaluator = evaluator,
                                             .random = random,
                                             .sourceCount = RANDOM_SOURCES,
                                             .commitsPerRun = RANDOM_COMMITS});
  const auto randomEvaluations = static_cast<double>(evaluator.evaluations()) /
                                 static_cast<double>(RUNS * RANDOM_COMMITS);
  const auto randomLiveBytes = static_cast<double>(graph.liveBytes()) /
                               static_cast<double>(fixture.values.size());
  WARN("random: evaluations per commit: " + std::to_string(randomEvaluations));
  WARN("random: median ns per write and commit, graph and evaluator: " +
       std::to_string(withEvaluator));
  WARN("random: live bytes per cell: " + std::to_string(randomLiveBytes));

  auto log = std::vector<std::uint8_t>{};
  const auto recordFixture = randomDag();
  auto recordEvaluator = evaluatorFor(recordFixture);
  auto recorder = RecordingEvaluator{recordEvaluator, log};
  auto recordGraph = observedGraph(recordFixture, recorder);
  auto recordRandom = SeededRandom{BENCH_SEED + 1};
  static_cast<void>(
      medianWriteAndCommitNs(WriteCommitPlan{.graph = recordGraph,
                                             .evaluator = recordEvaluator,
                                             .random = recordRandom,
                                             .sourceCount = RANDOM_SOURCES,
                                             .commitsPerRun = RANDOM_COMMITS}));

  const auto replayFixture = randomDag();
  auto replayEvaluator = evaluatorFor(replayFixture);
  auto replay = ReplayEvaluator{log};
  auto replayGraph = observedGraph(replayFixture, replay);
  auto replayRandom = SeededRandom{BENCH_SEED + 1};
  const auto graphOnly =
      medianWriteAndCommitNs(WriteCommitPlan{.graph = replayGraph,
                                             .evaluator = replayEvaluator,
                                             .random = replayRandom,
                                             .sourceCount = RANDOM_SOURCES,
                                             .commitsPerRun = RANDOM_COMMITS});
  CHECK(replay.cursor() == log.size());
  WARN("random: median ns per write and commit, graph only: " +
       std::to_string(graphOnly));
  CHECK(writeBenchMetrics({
      BenchMetric{.name = "random-write-commit-ns",
                  .value = withEvaluator,
                  .unit = "ns"},
      BenchMetric{.name = "random-graph-only-write-commit-ns",
                  .value = graphOnly,
                  .unit = "ns"},
      BenchMetric{.name = "random-evaluations-per-commit",
                  .value = randomEvaluations,
                  .unit = "count"},
      BenchMetric{.name = "random-live-bytes-per-cell",
                  .value = randomLiveBytes,
                  .unit = "bytes"},
  }));
}

TEST_CASE(
    "Benchmark: ten thousand derived cells in local fan-out, about twenty "
    "per source, one source write per commit",
    "[.bench]")
{
  const auto fixture = localFanOut();
  auto evaluator = BenchEvaluator{fixture.inputs, fixture.salts, fixture.cells,
                                  fixture.values};
  auto graph = observedGraph(fixture, evaluator);
  auto random = SeededRandom{BENCH_SEED + 2};
  const auto median =
      medianWriteAndCommitNs(WriteCommitPlan{.graph = graph,
                                             .evaluator = evaluator,
                                             .random = random,
                                             .sourceCount = LOCAL_SOURCES,
                                             .commitsPerRun = LOCAL_COMMITS});
  const auto localEvaluations = static_cast<double>(evaluator.evaluations()) /
                                static_cast<double>(RUNS * LOCAL_COMMITS);
  const auto localLiveBytes = static_cast<double>(graph.liveBytes()) /
                              static_cast<double>(fixture.values.size());
  WARN("local: evaluations per commit: " + std::to_string(localEvaluations));
  WARN("local: median ns per write and commit: " + std::to_string(median));
  WARN("local: live bytes per cell: " + std::to_string(localLiveBytes));
  CHECK(writeBenchMetrics({
      BenchMetric{.name = "local-write-commit-ns",
                  .value = median,
                  .unit = "ns"},
      BenchMetric{.name = "local-evaluations-per-commit",
                  .value = localEvaluations,
                  .unit = "count"},
      BenchMetric{.name = "local-live-bytes-per-cell",
                  .value = localLiveBytes,
                  .unit = "bytes"},
  }));
}

TEST_CASE("Benchmark: a commit with no writes on the local fan-out graph",
          "[.bench]")
{
  const auto fixture = localFanOut();
  auto evaluator = BenchEvaluator{fixture.inputs, fixture.salts, fixture.cells,
                                  fixture.values};
  auto graph = observedGraph(fixture, evaluator);
  const auto emptyNs = medianEmptyCommitNs(graph);
  WARN("empty: median ns per begin and commit: " + std::to_string(emptyNs));
  CHECK(evaluator.evaluations() == 0);
  CHECK(writeBenchMetrics(
      {BenchMetric{.name = "empty-begin-commit-ns",
                   .value = emptyNs,
                   .unit = "ns"},
       BenchMetric{.name = "peak-rss",
                   .value = static_cast<double>(peakResidentBytes()),
                   .unit = "bytes"}}));
}
