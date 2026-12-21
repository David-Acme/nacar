#include "property.hxx"
#include "runtime/reactive/cell.hxx"
#include "runtime/reactive/graph-builder.hxx"
#include "runtime/reactive/graph.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/test/seeded-random.hxx>
#include <optional>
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
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;

constexpr auto GRAPH_SEED = std::uint64_t{20261601};
constexpr auto MAX_CELLS = std::size_t{2000};
constexpr auto MAX_INPUTS = std::size_t{3};
constexpr auto MAX_TRANSACTIONS = std::size_t{6};
constexpr auto MAX_WRITES = std::size_t{4};
constexpr auto MAX_READS = std::size_t{3};
constexpr auto MODULUS = std::int64_t{7};

struct Write
{
  CellId source = 0;
  std::int64_t delta = 0;
};

struct Transaction
{
  std::vector<CellId> observe;
  std::vector<Write> writes;
  std::vector<CellId> reads;
};

struct Scenario
{
  std::size_t cellCount = 0;
  std::size_t sourceCount = 0;
  std::vector<std::vector<CellId>> inputs;
  std::vector<std::int64_t> salts;
  std::vector<std::int64_t> initialSources;
  std::vector<CellId> initialObserved;
  std::vector<Transaction> transactions;
};

std::size_t pick(SeededRandom& random, std::size_t bound)
{
  return bound == 0 ? 0 : random.below(bound);
}

Scenario randomScenario(SeededRandom& random)
{
  auto scenario = Scenario{};
  scenario.cellCount = 1 + static_cast<std::size_t>(random.below(MAX_CELLS));
  scenario.sourceCount = 1 + pick(random, scenario.cellCount);
  scenario.inputs.resize(scenario.cellCount);
  scenario.salts.resize(scenario.cellCount);
  scenario.initialSources.resize(scenario.sourceCount);
  for (auto cell = std::size_t{0}; cell < scenario.cellCount; ++cell) {
    scenario.salts[cell] = random.between(0, MODULUS - 1);
    if (cell < scenario.sourceCount) {
      scenario.initialSources[cell] = random.between(0, MODULUS - 1);
      continue;
    }
    const auto count = random.below(MAX_INPUTS + 1);
    for (auto index = std::size_t{0}; index < count; ++index) {
      scenario.inputs[cell].push_back(static_cast<CellId>(pick(random, cell)));
    }
  }
  for (auto cell = std::size_t{0}; cell < scenario.cellCount; ++cell) {
    if (random.below(4) == 0) {
      scenario.initialObserved.push_back(static_cast<CellId>(cell));
    }
  }
  const auto transactions = 1 + random.below(MAX_TRANSACTIONS);
  for (auto index = std::size_t{0}; index < transactions; ++index) {
    auto transaction = Transaction{};
    if (random.below(5) == 0) {
      transaction.observe.push_back(
          static_cast<CellId>(pick(random, scenario.cellCount)));
    }
    const auto writes = random.below(MAX_WRITES + 1);
    for (auto write = std::size_t{0}; write < writes; ++write) {
      transaction.writes.push_back(
          Write{.source =
                    static_cast<CellId>(pick(random, scenario.sourceCount)),
                .delta = random.between(1, MODULUS - 1)});
    }
    const auto reads = random.below(MAX_READS + 1);
    for (auto read = std::size_t{0}; read < reads; ++read) {
      transaction.reads.push_back(
          static_cast<CellId>(pick(random, scenario.cellCount)));
    }
    scenario.transactions.push_back(std::move(transaction));
  }
  return scenario;
}

class Harness final : public Evaluator
{
public:
  explicit Harness(const Scenario& scenario)
      : scenario_{scenario}, values_(scenario.cellCount, 0),
        stamps_(scenario.cellCount, 0), evaluatedAt_(scenario.cellCount, 0),
        evaluatedIn_(scenario.cellCount, 0)
  {
    for (auto cell = std::size_t{0}; cell < scenario.cellCount; ++cell) {
      if (cell < scenario.sourceCount) {
        values_[cell] = scenario.initialSources[cell];
        continue;
      }
      values_[cell] = compute(static_cast<CellId>(cell), values_);
    }
    for (auto cell = std::size_t{0}; cell < scenario.cellCount; ++cell) {
      if (cell < scenario.sourceCount) {
        static_cast<void>(builder_.addSource());
      }
      else {
        static_cast<void>(builder_.addDerived(static_cast<BindingIndex>(cell)));
      }
    }
    for (auto cell = std::size_t{0}; cell < scenario.cellCount; ++cell) {
      for (const auto input : scenario.inputs[cell]) {
        builder_.addEdge(input, static_cast<CellId>(cell));
      }
    }
  }

  GraphBuilder& builder() { return builder_; }

  bool evaluate(BindingIndex binding) override
  {
    const auto cell = static_cast<CellId>(binding);
    if (evaluatedIn_[cell] == transaction_) {
      fail("cell " + std::to_string(cell) +
           " was evaluated twice in transaction " +
           std::to_string(transaction_));
    }
    evaluatedIn_[cell] = transaction_;
    if (!hasChangedInputSince(cell)) {
      fail("cell " + std::to_string(cell) +
           " was evaluated though no input changed since its last evaluation");
    }
    evaluatedAt_[cell] = sequence_;
    const auto next = compute(cell, values_);
    if (next == values_[cell]) {
      return false;
    }
    values_[cell] = next;
    stamps_[cell] = ++sequence_;
    return true;
  }

  void beginTransaction()
  {
    ++transaction_;
    before_ = values_;
  }

  void write(CellId source, std::int64_t delta)
  {
    values_[source] = (values_[source] + delta) % MODULUS;
    stamps_[source] = ++sequence_;
  }

  std::vector<std::int64_t> naive() const
  {
    auto expected = std::vector<std::int64_t>(scenario_.cellCount, 0);
    for (auto cell = std::size_t{0}; cell < scenario_.cellCount; ++cell) {
      if (cell < scenario_.sourceCount) {
        expected[cell] = values_[cell];
      }
      else {
        expected[cell] = compute(static_cast<CellId>(cell), expected);
      }
    }
    return expected;
  }

  const std::vector<std::int64_t>& values() const { return values_; }

  const std::vector<std::int64_t>& before() const { return before_; }

  const std::optional<std::string>& violation() const { return violation_; }

  void fail(std::string message)
  {
    if (!violation_) {
      violation_ = std::move(message);
    }
  }

private:
  std::int64_t compute(CellId cell,
                       const std::vector<std::int64_t>& values) const
  {
    auto sum = scenario_.salts[cell];
    for (const auto input : scenario_.inputs[cell]) {
      sum += values[input];
    }
    return sum % MODULUS;
  }

  bool hasChangedInputSince(CellId cell) const
  {
    for (const auto input : scenario_.inputs[cell]) {
      if (stamps_[input] > evaluatedAt_[cell]) {
        return true;
      }
    }
    return false;
  }

  const Scenario& scenario_;
  GraphBuilder builder_;
  std::vector<std::int64_t> values_;
  std::vector<std::int64_t> before_;
  std::vector<std::uint64_t> stamps_;
  std::vector<std::uint64_t> evaluatedAt_;
  std::vector<std::uint64_t> evaluatedIn_;
  std::uint64_t sequence_ = 0;
  std::uint64_t transaction_ = 0;
  std::optional<std::string> violation_;
};

std::optional<std::string> checkScenario(const Scenario& scenario)
{
  auto harness = Harness{scenario};
  auto frozen = harness.builder().freeze();
  if (!frozen) {
    return std::string{"the scenario graph did not freeze"};
  }
  auto graph = Graph{std::move(*frozen), harness};
  auto observed = std::vector<bool>(scenario.cellCount, false);
  auto observedCells = std::vector<CellId>{};
  const auto observe = [&](CellId cell) {
    if (!observed[cell]) {
      observed[cell] = true;
      observedCells.push_back(cell);
    }
    static_cast<void>(graph.observe(cell));
  };
  for (const auto cell : scenario.initialObserved) {
    observe(cell);
  }

  for (const auto& transaction : scenario.transactions) {
    for (const auto cell : transaction.observe) {
      observe(cell);
    }
    harness.beginTransaction();
    static_cast<void>(graph.begin());
    auto wroteIn = std::vector<bool>(scenario.cellCount, false);
    for (const auto& write : transaction.writes) {
      wroteIn[write.source] = true;
      harness.write(write.source, write.delta);
      if (!graph.write(write.source).has_value()) {
        return std::string{"a write inside a transaction was refused"};
      }
    }
    for (const auto cell : transaction.reads) {
      if (!graph.read(cell).has_value()) {
        return std::string{"a read inside a transaction was refused"};
      }
      if (harness.values()[cell] != harness.naive()[cell]) {
        return "read of cell " + std::to_string(cell) + " returned " +
               std::to_string(harness.values()[cell]) + ", expected " +
               std::to_string(harness.naive()[cell]);
      }
    }
    auto committed = graph.commit();
    if (!committed.has_value()) {
      return std::string{"a commit was refused"};
    }
    if (harness.violation()) {
      return harness.violation();
    }
    const auto expected = harness.naive();
    for (const auto cell : observedCells) {
      if (harness.values()[cell] != expected[cell]) {
        return "observed cell " + std::to_string(cell) + " holds " +
               std::to_string(harness.values()[cell]) +
               ", a full recompute gives " + std::to_string(expected[cell]);
      }
    }
    auto reported = std::vector<CellId>{};
    for (const auto cell : *committed) {
      reported.push_back(cell);
    }
    const auto changedInTransaction = [&](CellId cell) {
      return harness.before()[cell] != harness.values()[cell] || wroteIn[cell];
    };
    auto changed = std::vector<CellId>{};
    for (const auto cell : observedCells) {
      if (changedInTransaction(cell)) {
        changed.push_back(cell);
      }
    }
    if (reported.size() != changed.size()) {
      return std::string{"commit reported a different number of changed cells "
                         "than the naive comparison"};
    }
    for (const auto cell : reported) {
      if (!observed[cell] || !changedInTransaction(cell)) {
        return "commit reported cell " + std::to_string(cell) +
               ", which is not an observed cell that changed";
      }
    }
  }
  return std::nullopt;
}
}

TEST_CASE("Random graphs agree with a naive full recompute, evaluate once per "
          "transaction and cut off equal results")
{
  checkProperty(PropertySpec{.name = "reactive graph random scripts",
                             .seed = GRAPH_SEED,
                             .generate = randomScenario,
                             .check = checkScenario});
}
