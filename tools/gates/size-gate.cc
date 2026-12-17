#include "gates/size-gate.hxx"

#include "gates/budget-file.hxx"
#include "gates/budget-math.hxx"
#include "gates/gate-errors.hxx"
#include "gates/process.hxx"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fmt/base.h>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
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
constexpr auto SCRATCH_DIRECTORY = std::string_view{"gate-size"};
constexpr auto LINUX = std::string_view{"linux"};
constexpr auto SECTIONS_SHOWN = std::size_t{5};
constexpr auto SECTION_FIELDS = std::size_t{3};

std::vector<std::pair<std::uint64_t, std::string>>
sectionsOf(std::string_view text)
{
  auto sections = std::vector<std::pair<std::uint64_t, std::string>>{};
  for (const auto line : splitFields(text, '\n')) {
    auto fields = std::vector<std::string_view>{};
    for (const auto word : splitFields(line, ' ')) {
      if (!word.empty()) {
        fields.push_back(word);
      }
    }
    if (fields.size() != SECTION_FIELDS || fields[0] == "Total") {
      continue;
    }
    auto bytes = std::uint64_t{0};
    const auto parsed =
        std::from_chars(fields[1].data(), fields[1].data() + fields[1].size(),
                        bytes);
    if (parsed.ec == std::errc{} &&
        parsed.ptr == fields[1].data() + fields[1].size()) {
      sections.emplace_back(bytes, std::string{fields[0]});
    }
  }
  std::ranges::sort(sections, std::greater<>{});
  if (sections.size() > SECTIONS_SHOWN) {
    sections.resize(SECTIONS_SHOWN);
  }
  return sections;
}

void printSections(const std::filesystem::path& file)
{
  const auto report =
      runProcess(ProcessRequest{.program = "size",
                                .arguments = {"-A", file.string()},
                                .environment = measurementEnvironment()});
  if (!report || report->exitCode != 0) {
    fmt::print("    sections: unavailable (size -A did not run)\n");
    return;
  }
  for (const auto& [bytes, name] : sectionsOf(report->output)) {
    fmt::print("    section {:<28}{:>12} bytes\n", name, bytes);
  }
}
}

Result<bool> runSizeGate(const std::filesystem::path& root)
{
  if (!measurementSupported()) {
    fmt::print(
        "size: not measured on this host, sizes are measured on Linux\n");
    return true;
  }
  const auto budgets = readBudgets(root / std::filesystem::path{BUDGET_FILE});
  if (!budgets) {
    return tl::unexpected<Error>{budgets.error()};
  }
  const auto buildDirectory = root / std::filesystem::path{BUILD_DIRECTORY};
  auto error = std::error_code{};
  if (!std::filesystem::is_directory(buildDirectory, error)) {
    return fail(gate_errors::BUILD_MISSING, buildDirectory.string());
  }
  const auto scratch =
      buildDirectory / std::filesystem::path{SCRATCH_DIRECTORY};
  std::filesystem::create_directories(scratch, error);
  if (error) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot create " + scratch.string());
  }

  auto passed = true;
  auto index = std::size_t{0};
  fmt::print("size: stripped copies of the release targets, build/release\n");
  fmt::print("{:<24}{:>12}{:>14}{:>14}  {}\n", "target", "bytes", "budget",
             "limit", "status");
  for (const auto& budget : *budgets) {
    if (budget.kind != BudgetKind::size || !appliesToPlatform(budget, LINUX)) {
      continue;
    }
    index += 1U;
    const auto built = buildDirectory / std::filesystem::path{budget.path};
    if (!std::filesystem::exists(built, error)) {
      fmt::print("{:<24}{:>12}{:>14.0f}{:>14.0f}  pending: {} is not built\n",
                 budget.target, "-", budget.budget,
                 limitOf(budget.budget, budget.marginPercent), budget.path);
      continue;
    }
    const auto copy =
        scratch / (std::to_string(index) + "-" + built.filename().string());
    std::filesystem::copy_file(
        built, copy, std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
      return fail(gate_errors::MEASUREMENT_FAILED,
                  "cannot copy " + built.string());
    }
    const auto stripped =
        runProcess(ProcessRequest{.program = "strip",
                                  .arguments = {copy.string()},
                                  .environment = measurementEnvironment()});
    if (!stripped) {
      return tl::unexpected<Error>{stripped.error()};
    }
    if (stripped->exitCode != 0) {
      return fail(gate_errors::MEASUREMENT_FAILED,
                  "strip failed on " + copy.string());
    }
    const auto bytes = std::filesystem::file_size(copy, error);
    if (error) {
      return fail(gate_errors::MEASUREMENT_FAILED,
                  "cannot size " + copy.string());
    }
    const auto limit = limitOf(budget.budget, budget.marginPercent);
    const auto within = withinLimit(static_cast<double>(bytes), limit);
    fmt::print("{:<24}{:>12}{:>14.0f}{:>14.0f}  {}\n", budget.target, bytes,
               budget.budget, limit, within ? "ok" : "OVER");
    if (!within) {
      passed = false;
      fmt::print("size: {} is {} bytes, over its limit of {:.0f} bytes (budget "
                 "{:.0f} bytes, margin {:.0f}%)\n",
                 budget.target, bytes, limit, budget.budget,
                 budget.marginPercent);
    }
    printSections(copy);
  }
  fmt::print("size: {}\n", passed ? "passed" : "failed");
  return passed;
}
}
