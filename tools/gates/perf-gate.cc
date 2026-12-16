#include "gates/perf-gate.hxx"

#include "gates/benchmark-manifest.hxx"
#include "gates/budget-file.hxx"
#include "gates/budget-math.hxx"
#include "gates/file-tree.hxx"
#include "gates/gate-errors.hxx"
#include "gates/process.hxx"
#include "gates/report.hxx"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fmt/base.h>
#include <fmt/format.h>
#include <functional>
#include <map>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <ranges>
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
constexpr auto SCRATCH_DIRECTORY = std::string_view{"gate-perf"};
constexpr auto LINUX = std::string_view{"linux"};
constexpr auto RUNS = std::size_t{5};
constexpr auto METRICS_VARIABLE = "NACAR_BENCH_METRICS_FILE=";

Result<void> record(Benchmark& benchmark, const MetricLine& metric)
{
  auto& series = benchmark.metrics[metric.name];
  if (series.values.empty()) {
    series.unit = metric.unit;
  }
  else if (series.unit != metric.unit) {
    return fail(gate_errors::MALFORMED_METRIC,
                benchmark.name + " changed the unit of " + metric.name);
  }
  series.values.push_back(metric.value);
  return {};
}

Result<void> runBenchmark(const std::filesystem::path& scratch,
                          Benchmark& benchmark)
{
  for (auto run = std::size_t{0}; run < RUNS; ++run) {
    const auto file =
        scratch / (benchmark.name + "-" + std::to_string(run) + ".metrics");
    auto error = std::error_code{};
    std::filesystem::remove(file, error);
    auto environment = measurementEnvironment();
    environment.push_back(std::string{METRICS_VARIABLE} + file.string());
    const auto result =
        runProcess(ProcessRequest{.program = benchmark.path,
                                  .arguments = benchmark.arguments,
                                  .environment = environment});
    if (!result) {
      return tl::unexpected<Error>{result.error()};
    }
    if (result->exitCode != 0) {
      return fail(gate_errors::MEASUREMENT_FAILED,
                  benchmark.name + " exited with " +
                      std::to_string(result->exitCode));
    }
    const auto text = readFile(file);
    if (!text) {
      continue;
    }
    const auto metrics = parseMetricLines(*text);
    if (!metrics) {
      return tl::unexpected<Error>{metrics.error()};
    }
    for (const auto& metric : *metrics) {
      const auto recorded = record(benchmark, metric);
      if (!recorded) {
        return recorded;
      }
    }
  }
  return {};
}
}

Result<bool> runPerfGate(const std::filesystem::path& root)
{
  if (!measurementSupported()) {
    fmt::print(
        "perf: not measured on this host, timings are measured on Linux\n");
    return true;
  }
  const auto budgets = readBudgets(root / std::filesystem::path{BUDGET_FILE});
  if (!budgets) {
    return tl::unexpected<Error>{budgets.error()};
  }
  const auto buildDirectory = root / std::filesystem::path{BUILD_DIRECTORY};
  auto benchmarks =
      readManifest(root, buildDirectory / std::filesystem::path{MANIFEST});
  if (!benchmarks) {
    return tl::unexpected<Error>{benchmarks.error()};
  }
  const auto scratch =
      buildDirectory / std::filesystem::path{SCRATCH_DIRECTORY};
  auto error = std::error_code{};
  std::filesystem::create_directories(scratch, error);
  if (error) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot create " + scratch.string());
  }
  for (auto& benchmark : *benchmarks) {
    if (!std::filesystem::exists(benchmark.path, error)) {
      return fail(gate_errors::BUILD_MISSING, benchmark.path.string());
    }
    const auto ran = runBenchmark(scratch, benchmark);
    if (!ran) {
      return tl::unexpected<Error>{ran.error()};
    }
  }

  const auto load = loadAverage();
  auto passed = true;
  fmt::print(
      "perf: median of {} runs per benchmark, build/release, load average {}\n",
      RUNS, load);
  for (const auto& benchmark : *benchmarks) {
    fmt::print("benchmark {}\n", benchmark.name);
    auto covered = std::set<std::string>{};
    for (const auto& budget : *budgets) {
      if (budget.kind != BudgetKind::metric ||
          !appliesToPlatform(budget, LINUX) ||
          budget.target != benchmark.name) {
        continue;
      }
      covered.insert(budget.metric);
      const auto limit = limitOf(budget.budget, budget.marginPercent);
      const auto series = benchmark.metrics.find(budget.metric);
      if (series == benchmark.metrics.end()) {
        passed = false;
        fmt::print("perf: {} of {} is not reported by the benchmark\n",
                   budget.metric, budget.target);
        printRow(Row{.metric = budget.metric,
                     .unit = budget.unit,
                     .measured = "-",
                     .budget = fmt::format("{}", budget.budget),
                     .limit = fmt::format("{}", limit),
                     .status = "missing"});
        continue;
      }
      const auto value = medianOf(series->second.values);
      const auto unitMatches = series->second.unit == budget.unit;
      const auto within = unitMatches && withinLimit(value, limit);
      auto status = std::string{"ok"};
      if (!unitMatches) {
        status = "unit";
      }
      else if (!within) {
        status = "OVER";
      }
      if (!unitMatches) {
        fmt::print("perf: {} of {} is in {}, the budget is in {}\n",
                   budget.metric, budget.target, series->second.unit,
                   budget.unit);
      }
      else if (!within) {
        fmt::print("perf: {} of {} is {} {}, over its limit of {} {} (budget "
                   "{} {}, margin {}%); load average {}\n",
                   budget.metric, budget.target, value, budget.unit, limit,
                   budget.unit, budget.budget, budget.unit,
                   budget.marginPercent, load);
      }
      passed = passed && within;
      printRow(Row{.metric = budget.metric,
                   .unit = budget.unit,
                   .measured = fmt::format("{}", value),
                   .budget = fmt::format("{}", budget.budget),
                   .limit = fmt::format("{}", limit),
                   .status = status});
    }
    for (const auto& [metric, series] : benchmark.metrics) {
      if (covered.contains(metric)) {
        continue;
      }
      printRow(Row{.metric = metric,
                   .unit = series.unit,
                   .measured = fmt::format("{}", medianOf(series.values)),
                   .budget = "-",
                   .limit = "-",
                   .status = "no budget"});
    }
  }
  fmt::print("not registered, pending (no measurement yet):\n");
  for (const auto& budget : *budgets) {
    if (budget.kind != BudgetKind::metric ||
        !appliesToPlatform(budget, LINUX)) {
      continue;
    }
    const auto registered =
        std::ranges::any_of(*benchmarks, [&budget](const Benchmark& benchmark) {
          return benchmark.name == budget.target;
        });
    if (!registered) {
      printRow(Row{.metric = budget.target + " " + budget.metric,
                   .unit = budget.unit,
                   .measured = "-",
                   .budget = fmt::format("{}", budget.budget),
                   .limit = fmt::format("{}", limitOf(budget.budget,
                                                      budget.marginPercent)),
                   .status = "pending"});
    }
  }
  fmt::print("perf: {}\n", passed ? "passed" : "failed");
  return passed;
}
}
