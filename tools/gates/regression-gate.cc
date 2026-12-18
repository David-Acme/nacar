#include "gates/regression-gate.hxx"

#include "gates/benchmark-manifest.hxx"
#include "gates/budget-file.hxx"
#include "gates/budget-math.hxx"
#include "gates/file-tree.hxx"
#include "gates/gate-errors.hxx"
#include "gates/process.hxx"
#include "gates/report.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fmt/base.h>
#include <fmt/format.h>
#include <functional>
#include <map>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto BUDGET_FILE = std::string_view{"budgets/budgets.toml"};
constexpr auto BUILD_DIRECTORY = std::string_view{"build/release"};
constexpr auto MANIFEST = std::string_view{"nacar-benchmarks.txt"};
constexpr auto SCRATCH_DIRECTORY = std::string_view{"gate-regression"};
constexpr auto LINUX = std::string_view{"linux"};
constexpr auto INSTRUCTIONS_KIND = std::string_view{"instructions"};
constexpr auto WALL_CLOCK_KIND = std::string_view{"wall-clock"};
constexpr auto VALGRIND = std::string_view{"valgrind"};
constexpr auto CACHEGRIND_TOOL = std::string_view{"--tool=cachegrind"};
constexpr auto CACHE_SIMULATION_OFF = std::string_view{"--cache-sim=no"};
constexpr auto CACHEGRIND_OUTPUT = std::string_view{"--cachegrind-out-file="};
constexpr auto VALGRIND_LOG = std::string_view{"--log-file="};
constexpr auto METRICS_VARIABLE = std::string_view{"NACAR_BENCH_METRICS_FILE="};
constexpr auto WALL_CLOCK_RUNS = std::size_t{30};

struct Runs
{
  std::vector<std::vector<MetricLine>> head;
  std::vector<std::vector<MetricLine>> base;
};

struct Sample
{
  std::vector<double> values;
  std::string unit;
};

Result<std::vector<Benchmark>> manifestOf(const std::filesystem::path& root)
{
  return readManifest(root, root / std::filesystem::path{BUILD_DIRECTORY} /
                                std::filesystem::path{MANIFEST});
}

Result<std::filesystem::path> scratchOf(const std::filesystem::path& head)
{
  auto scratch = head / std::filesystem::path{BUILD_DIRECTORY} /
                 std::filesystem::path{SCRATCH_DIRECTORY};
  auto error = std::error_code{};
  std::filesystem::create_directories(scratch, error);
  if (error) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot create " + scratch.string());
  }
  return scratch;
}

std::optional<Benchmark> findBenchmark(const std::vector<Benchmark>& benchmarks,
                                       const std::string& name)
{
  const auto found =
      std::ranges::find_if(benchmarks, [&name](const Benchmark& benchmark) {
        return benchmark.name == name;
      });
  if (found == benchmarks.end()) {
    return std::nullopt;
  }
  return *found;
}

std::vector<Budget> budgetsOfKind(const std::vector<Budget>& budgets,
                                  BudgetKind kind)
{
  auto selected = std::vector<Budget>{};
  for (const auto& budget : budgets) {
    if (budget.kind == kind && appliesToPlatform(budget, LINUX)) {
      selected.push_back(budget);
    }
  }
  return selected;
}

Result<BudgetKind> budgetKindOf(std::string_view kind)
{
  if (kind == INSTRUCTIONS_KIND) {
    return BudgetKind::instructions;
  }
  if (kind == WALL_CLOCK_KIND) {
    return BudgetKind::wallClock;
  }
  return fail(gate_errors::UNKNOWN_BUDGET_KIND, std::string{kind});
}

Result<std::vector<Budget>> linuxBudgetsOf(const std::filesystem::path& root,
                                           std::string_view kind)
{
  const auto budgetKind = budgetKindOf(kind);
  if (!budgetKind) {
    return tl::unexpected<Error>{budgetKind.error()};
  }
  const auto budgets = readBudgets(root / std::filesystem::path{BUDGET_FILE});
  if (!budgets) {
    return tl::unexpected<Error>{budgets.error()};
  }
  auto selected = budgetsOfKind(*budgets, *budgetKind);
  if (selected.empty()) {
    return fail(gate_errors::BUDGET_FILE_INVALID, "no " + std::string{kind} +
                                                      " budget for linux in " +
                                                      root.string());
  }
  return selected;
}

Result<void> requireBuilt(const Benchmark& benchmark)
{
  auto error = std::error_code{};
  if (!std::filesystem::exists(benchmark.path, error)) {
    return fail(gate_errors::BUILD_MISSING, benchmark.path.string());
  }
  return {};
}

struct SideMeasurementSpec
{
  const std::filesystem::path& scratch;
  std::string_view side;
  const Benchmark& benchmark;
};

Result<std::uint64_t> instructionsOf(SideMeasurementSpec spec)
{
  const auto prefix = std::string{spec.side} + "-" + spec.benchmark.name;
  const auto output = spec.scratch / (prefix + ".cachegrind");
  const auto log = spec.scratch / (prefix + ".valgrind.log");
  auto error = std::error_code{};
  std::filesystem::remove(output, error);
  auto arguments =
      std::vector<std::string>{std::string{CACHEGRIND_TOOL},
                               std::string{CACHE_SIMULATION_OFF},
                               std::string{CACHEGRIND_OUTPUT} + output.string(),
                               std::string{VALGRIND_LOG} + log.string(),
                               spec.benchmark.path.string()};
  arguments.insert(arguments.end(), spec.benchmark.arguments.begin(),
                   spec.benchmark.arguments.end());
  const auto result = runProcess(
      ProcessRequest{.program = std::filesystem::path{std::string{VALGRIND}},
                     .arguments = arguments,
                     .environment = measurementEnvironment()});
  if (!result) {
    return tl::unexpected<Error>{result.error()};
  }
  if (result->exitCode != 0) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                spec.benchmark.name + " under valgrind exited with " +
                    std::to_string(result->exitCode));
  }
  const auto text = readFile(output);
  if (!text) {
    return fail(gate_errors::CACHEGRIND_SUMMARY_INVALID,
                output.string() + " was not written");
  }
  return parseCachegrindSummary(*text);
}

struct RunSpec
{
  const std::filesystem::path& scratch;
  std::string_view side;
  const Benchmark& benchmark;
  std::size_t run;
  std::vector<std::vector<MetricLine>>& samples;
};

Result<void> appendRun(RunSpec spec)
{
  const auto file =
      spec.scratch / (std::string{spec.side} + "-" + spec.benchmark.name + "-" +
                      std::to_string(spec.run) + ".metrics");
  auto error = std::error_code{};
  std::filesystem::remove(file, error);
  auto environment = measurementEnvironment();
  environment.push_back(std::string{METRICS_VARIABLE} + file.string());
  const auto result =
      runProcess(ProcessRequest{.program = spec.benchmark.path,
                                .arguments = spec.benchmark.arguments,
                                .environment = environment});
  if (!result) {
    return tl::unexpected<Error>{result.error()};
  }
  if (result->exitCode != 0) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                spec.benchmark.name + " exited with " +
                    std::to_string(result->exitCode));
  }
  auto metrics = std::vector<MetricLine>{};
  if (const auto text = readFile(file); text) {
    const auto parsed = parseMetricLines(*text);
    if (!parsed) {
      return tl::unexpected<Error>{parsed.error()};
    }
    metrics = *parsed;
  }
  spec.samples.push_back(std::move(metrics));
  return {};
}

struct InterleavedSpec
{
  const std::filesystem::path& scratch;
  const Benchmark& headBenchmark;
  const Benchmark& baseBenchmark;
};

Result<Runs> measureInterleaved(InterleavedSpec spec)
{
  auto runs = Runs{};
  for (auto run = std::size_t{0}; run < WALL_CLOCK_RUNS; ++run) {
    auto ran = Result<void>{};
    if (run % 2U == 0U) {
      ran = appendRun(RunSpec{.scratch = spec.scratch,
                              .side = "base",
                              .benchmark = spec.baseBenchmark,
                              .run = run,
                              .samples = runs.base});
      if (ran) {
        ran = appendRun(RunSpec{.scratch = spec.scratch,
                                .side = "head",
                                .benchmark = spec.headBenchmark,
                                .run = run,
                                .samples = runs.head});
      }
    }
    else {
      ran = appendRun(RunSpec{.scratch = spec.scratch,
                              .side = "head",
                              .benchmark = spec.headBenchmark,
                              .run = run,
                              .samples = runs.head});
      if (ran) {
        ran = appendRun(RunSpec{.scratch = spec.scratch,
                                .side = "base",
                                .benchmark = spec.baseBenchmark,
                                .run = run,
                                .samples = runs.base});
      }
    }
    if (!ran) {
      return tl::unexpected<Error>{ran.error()};
    }
  }
  return runs;
}

Sample sampleOf(const std::vector<std::vector<MetricLine>>& runs,
                std::string_view metric)
{
  auto sample = Sample{};
  for (const auto& run : runs) {
    for (const auto& line : run) {
      if (line.name != metric) {
        continue;
      }
      if (sample.unit.empty()) {
        sample.unit = line.unit;
      }
      sample.values.push_back(line.value);
    }
  }
  return sample;
}
}

Result<std::set<std::string>>
benchmarkTargets(const std::filesystem::path& root, std::string_view kind)
{
  const auto selected = linuxBudgetsOf(root, kind);
  if (!selected) {
    return tl::unexpected<Error>{selected.error()};
  }
  auto targets = std::set<std::string>{};
  for (const auto& budget : *selected) {
    targets.insert(budget.target);
  }
  return targets;
}

Result<bool> runInstructionsGate(const std::filesystem::path& head,
                                 const std::filesystem::path& base)
{
  if (!measurementSupported()) {
    fmt::print("instructions: not measured on this host, instruction counts "
               "are measured on Linux\n");
    return true;
  }
  const auto selected = linuxBudgetsOf(head, INSTRUCTIONS_KIND);
  if (!selected) {
    return tl::unexpected<Error>{selected.error()};
  }
  const auto headBenchmarks = manifestOf(head);
  if (!headBenchmarks) {
    return tl::unexpected<Error>{headBenchmarks.error()};
  }
  const auto baseBenchmarks = manifestOf(base);
  if (!baseBenchmarks) {
    return tl::unexpected<Error>{baseBenchmarks.error()};
  }
  const auto scratch = scratchOf(head);
  if (!scratch) {
    return tl::unexpected<Error>{scratch.error()};
  }
  fmt::print("instructions: Valgrind cachegrind, cache simulation off, head "
             "against base, load average {}\n",
             loadAverage());
  auto passed = true;
  for (const auto& budget : *selected) {
    fmt::print("benchmark {}\n", budget.target);
    const auto headBenchmark = findBenchmark(*headBenchmarks, budget.target);
    if (!headBenchmark) {
      fmt::print("instructions: {} is not registered in head, pending\n",
                 budget.target);
      continue;
    }
    const auto baseBenchmark = findBenchmark(*baseBenchmarks, budget.target);
    if (!baseBenchmark) {
      fmt::print("instructions: {} is not registered in base, pending\n",
                 budget.target);
      continue;
    }
    if (const auto built = requireBuilt(*headBenchmark); !built) {
      return tl::unexpected<Error>{built.error()};
    }
    if (const auto built = requireBuilt(*baseBenchmark); !built) {
      return tl::unexpected<Error>{built.error()};
    }
    const auto headCount =
        instructionsOf(SideMeasurementSpec{.scratch = *scratch,
                                           .side = "head",
                                           .benchmark = *headBenchmark});
    if (!headCount) {
      return tl::unexpected<Error>{headCount.error()};
    }
    const auto baseCount =
        instructionsOf(SideMeasurementSpec{.scratch = *scratch,
                                           .side = "base",
                                           .benchmark = *baseBenchmark});
    if (!baseCount) {
      return tl::unexpected<Error>{baseCount.error()};
    }
    const auto limit =
        limitOf(static_cast<double>(*baseCount), budget.marginPercent);
    const auto within = withinLimit(static_cast<double>(*headCount), limit);
    if (!within) {
      fmt::print("instructions: {} is {} instructions, over its limit of {} "
                 "(base {}, margin {}%)\n",
                 budget.target, *headCount, limit, *baseCount,
                 budget.marginPercent);
    }
    passed = passed && within;
    printRow(Row{.metric = "instructions",
                 .unit = budget.unit,
                 .measured = fmt::format("{}", *headCount),
                 .budget = fmt::format("{}", *baseCount),
                 .limit = fmt::format("{:.0f}", limit),
                 .status = within ? "ok" : "OVER"});
  }
  fmt::print("instructions: {}\n", passed ? "passed" : "failed");
  return passed;
}

Result<bool> runWallClockGate(const std::filesystem::path& head,
                              const std::filesystem::path& base)
{
  if (!measurementSupported()) {
    fmt::print("wall-clock: not measured on this host, timings are measured "
               "on Linux\n");
    return true;
  }
  const auto selected = linuxBudgetsOf(head, WALL_CLOCK_KIND);
  if (!selected) {
    return tl::unexpected<Error>{selected.error()};
  }
  const auto headBenchmarks = manifestOf(head);
  if (!headBenchmarks) {
    return tl::unexpected<Error>{headBenchmarks.error()};
  }
  const auto baseBenchmarks = manifestOf(base);
  if (!baseBenchmarks) {
    return tl::unexpected<Error>{baseBenchmarks.error()};
  }
  const auto scratch = scratchOf(head);
  if (!scratch) {
    return tl::unexpected<Error>{scratch.error()};
  }
  fmt::print("wall-clock: {} interleaved runs per side, head against base, "
             "Mann-Whitney U two-sided, load average {}\n",
             WALL_CLOCK_RUNS, loadAverage());
  auto passed = true;
  auto measured = std::map<std::string, Runs, std::less<>>{};
  for (const auto& budget : *selected) {
    fmt::print("benchmark {}\n", budget.target);
    const auto headBenchmark = findBenchmark(*headBenchmarks, budget.target);
    if (!headBenchmark) {
      fmt::print("wall-clock: {} is not registered in head, pending\n",
                 budget.target);
      continue;
    }
    const auto baseBenchmark = findBenchmark(*baseBenchmarks, budget.target);
    if (!baseBenchmark) {
      fmt::print("wall-clock: {} is not registered in base, pending\n",
                 budget.target);
      continue;
    }
    if (const auto built = requireBuilt(*headBenchmark); !built) {
      return tl::unexpected<Error>{built.error()};
    }
    if (const auto built = requireBuilt(*baseBenchmark); !built) {
      return tl::unexpected<Error>{built.error()};
    }
    if (!measured.contains(budget.target)) {
      auto runs =
          measureInterleaved(InterleavedSpec{.scratch = *scratch,
                                             .headBenchmark = *headBenchmark,
                                             .baseBenchmark = *baseBenchmark});
      if (!runs) {
        return tl::unexpected<Error>{runs.error()};
      }
      measured.emplace(budget.target, std::move(*runs));
    }
    const auto& runs = measured.at(budget.target);
    const auto headSample = sampleOf(runs.head, budget.metric);
    const auto baseSample = sampleOf(runs.base, budget.metric);
    if (headSample.values.size() != WALL_CLOCK_RUNS ||
        baseSample.values.size() != WALL_CLOCK_RUNS) {
      passed = false;
      fmt::print("wall-clock: {} of {} is not reported by the benchmark\n",
                 budget.metric, budget.target);
      printRow(Row{.metric = budget.metric,
                   .unit = budget.unit,
                   .measured = "-",
                   .budget = "-",
                   .limit = "-",
                   .status = "missing"});
      continue;
    }
    if (headSample.unit != budget.unit || baseSample.unit != budget.unit) {
      passed = false;
      fmt::print("wall-clock: {} of {} is in {}, the budget is in {}\n",
                 budget.metric, budget.target, headSample.unit, budget.unit);
      printRow(Row{.metric = budget.metric,
                   .unit = budget.unit,
                   .measured = "-",
                   .budget = "-",
                   .limit = "-",
                   .status = "unit"});
      continue;
    }
    const auto pValue = mannWhitneyPValue(headSample.values, baseSample.values);
    if (!pValue) {
      return tl::unexpected<Error>{pValue.error()};
    }
    const auto headMedian = medianOf(headSample.values);
    const auto baseMedian = medianOf(baseSample.values);
    const auto limit = limitOf(baseMedian, budget.marginPercent);
    const auto regressed = *pValue < budget.alpha && headMedian > limit;
    if (regressed) {
      fmt::print(
          "wall-clock: {} of {} is significantly slower: head median {} "
          "{}, over its limit of {} {} (base median {} {}, margin {}%)\n",
          budget.metric, budget.target, headMedian, budget.unit, limit,
          budget.unit, baseMedian, budget.unit, budget.marginPercent);
    }
    passed = passed && !regressed;
    printRow(Row{.metric = budget.metric,
                 .unit = budget.unit,
                 .measured = fmt::format("{:.1f}", headMedian),
                 .budget = fmt::format("{:.1f}", baseMedian),
                 .limit = fmt::format("{:.1f}", limit),
                 .status = regressed ? "OVER" : "ok"});
    fmt::print("  p-value {:.6f}, alpha {}, margin {}%\n", *pValue,
               budget.alpha, budget.marginPercent);
  }
  fmt::print("wall-clock: {}\n", passed ? "passed" : "failed");
  return passed;
}
}
