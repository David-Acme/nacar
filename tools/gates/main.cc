#include "gates/perf-gate.hxx"
#include "gates/regression-gate.hxx"
#include "gates/size-gate.hxx"
#include "gates/tree-gate.hxx"
#include "gates/violation.hxx"

#include <filesystem>
#include <fmt/base.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr int EXIT_CLEAN = 0;
constexpr int EXIT_VIOLATIONS = 1;
constexpr int EXIT_USAGE = 2;

void printViolation(const Violation& violation)
{
  if (violation.line == 0) {
    fmt::print("{}: {}\n", violation.path, violation.message);
    return;
  }
  fmt::print("{}:{}: {}\n", violation.path, violation.line, violation.message);
}

int errorExitCode(const Error& error)
{
  fmt::print(stderr, "nacar-gate: {}: {}\n", error.definition->message,
             error.detail);
  return EXIT_USAGE;
}

int exitCodeOf(const Result<bool>& outcome)
{
  if (!outcome) {
    return errorExitCode(outcome.error());
  }
  return *outcome ? EXIT_CLEAN : EXIT_VIOLATIONS;
}

int runGate(int argc, char* const* argv)
{
  const auto name = argc >= 2 ? std::string_view{argv[1]} : std::string_view{};
  if (name == "instructions" || name == "wall-clock") {
    if (argc != 4) {
      fmt::print(stderr,
                 "usage: nacar-gate <instructions|wall-clock> <head-root> "
                 "<base-root>\n");
      return EXIT_USAGE;
    }
    const auto outcome =
        name == "instructions"
            ? runInstructionsGate(std::filesystem::path{argv[2]},
                                  std::filesystem::path{argv[3]})
            : runWallClockGate(std::filesystem::path{argv[2]},
                               std::filesystem::path{argv[3]});
    return exitCodeOf(outcome);
  }
  if (name == "benchmark-targets") {
    if (argc != 4) {
      fmt::print(stderr, "usage: nacar-gate benchmark-targets "
                         "<instructions|wall-clock> <root>\n");
      return EXIT_USAGE;
    }
    const auto targets = benchmarkTargets(std::filesystem::path{argv[3]},
                                          std::string_view{argv[2]});
    if (!targets) {
      return errorExitCode(targets.error());
    }
    for (const auto& target : *targets) {
      fmt::print("{}\n", target);
    }
    return EXIT_CLEAN;
  }
  if (argc != 3) {
    fmt::print(stderr,
               "usage: nacar-gate <comments|banned|layout|log-content|licenses|"
               "abi|deps|includes|size|perf|instructions|wall-clock> <root>\n");
    return EXIT_USAGE;
  }
  if (std::string_view{argv[1]} == "size") {
    return exitCodeOf(runSizeGate(std::filesystem::path{argv[2]}));
  }
  if (std::string_view{argv[1]} == "perf") {
    return exitCodeOf(runPerfGate(std::filesystem::path{argv[2]}));
  }
  const auto result = checkTree(argv[1], std::filesystem::path{argv[2]});
  if (!result) {
    return errorExitCode(result.error());
  }
  for (const auto& violation : *result) {
    printViolation(violation);
  }
  return result->empty() ? EXIT_CLEAN : EXIT_VIOLATIONS;
}
}
}

int main(int argc, char* const* argv)
{
  return nacar::gates::runGate(argc, argv);
}
