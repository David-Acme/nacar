#include "gates/budget-file.hxx"

#include "gates/file-tree.hxx"
#include "gates/gate-errors.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <toml++/toml.hpp>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto BUDGET_ARRAY = std::string_view{"budget"};
constexpr auto SIZE_KIND = std::string_view{"size"};
constexpr auto METRIC_KIND = std::string_view{"metric"};
constexpr auto SIZE_UNIT = std::string_view{"bytes"};
constexpr auto INSTRUCTIONS_KIND = std::string_view{"instructions"};
constexpr auto WALL_CLOCK_KIND = std::string_view{"wall-clock"};
constexpr auto COUNT_UNIT = std::string_view{"count"};
constexpr auto NANOSECOND_UNIT = std::string_view{"ns"};
constexpr auto KNOWN_PLATFORMS =
    std::array<std::string_view, 3>{"linux", "windows", "macos"};

struct FieldProblemSpec
{
  std::size_t index;
  std::string_view key;
  std::string_view problem;
};

struct FieldSpec
{
  const toml::table& entry;
  std::size_t index;
  std::string_view key;
};

tl::unexpected<Error> invalid(FieldProblemSpec spec)
{
  return fail(gate_errors::BUDGET_FILE_INVALID,
              "budget " + std::to_string(spec.index + 1U) + ": " +
                  std::string{spec.key} + " " + std::string{spec.problem});
}

Result<std::string> textField(FieldSpec spec)
{
  const auto* node = spec.entry.get(spec.key);
  const auto* text = node == nullptr ? nullptr : node->as_string();
  if (text == nullptr || text->get().empty()) {
    return invalid(FieldProblemSpec{.index = spec.index,
                                    .key = spec.key,
                                    .problem = "must be a non-empty string"});
  }
  return text->get();
}

Result<double> numberField(FieldSpec spec)
{
  const auto* node = spec.entry.get(spec.key);
  if (node == nullptr) {
    return invalid(FieldProblemSpec{.index = spec.index,
                                    .key = spec.key,
                                    .problem = "is missing"});
  }
  auto value = 0.0;
  if (const auto* integer = node->as_integer(); integer != nullptr) {
    value = static_cast<double>(integer->get());
  }
  else if (const auto* floating = node->as_floating_point();
           floating != nullptr) {
    value = floating->get();
  }
  else {
    return invalid(FieldProblemSpec{.index = spec.index,
                                    .key = spec.key,
                                    .problem = "must be a number"});
  }
  if (value < 0.0) {
    return invalid(FieldProblemSpec{.index = spec.index,
                                    .key = spec.key,
                                    .problem = "must not be negative"});
  }
  return value;
}

Result<std::vector<std::string>> platformsField(const toml::table& entry,
                                                std::size_t index)
{
  const auto* node = entry.get("platforms");
  const auto* array = node == nullptr ? nullptr : node->as_array();
  if (array == nullptr || array->empty()) {
    return invalid(FieldProblemSpec{.index = index,
                                    .key = "platforms",
                                    .problem = "must be a non-empty array"});
  }
  auto platforms = std::vector<std::string>{};
  for (const auto& element : *array) {
    const auto* text = element.as_string();
    if (text == nullptr ||
        std::ranges::find(KNOWN_PLATFORMS, std::string_view{text->get()}) ==
            KNOWN_PLATFORMS.end()) {
      return invalid(FieldProblemSpec{.index = index,
                                      .key = "platforms",
                                      .problem = "names an unknown platform"});
    }
    platforms.push_back(text->get());
  }
  return platforms;
}

Result<Budget> parseEntry(const toml::table& entry, std::size_t index)
{
  auto budget = Budget{};
  auto name =
      textField(FieldSpec{.entry = entry, .index = index, .key = "name"});
  if (!name) {
    return tl::unexpected<Error>{name.error()};
  }
  budget.name = *name;
  auto spec =
      textField(FieldSpec{.entry = entry, .index = index, .key = "spec"});
  if (!spec) {
    return tl::unexpected<Error>{spec.error()};
  }
  budget.spec = *spec;
  auto kind =
      textField(FieldSpec{.entry = entry, .index = index, .key = "kind"});
  if (!kind) {
    return tl::unexpected<Error>{kind.error()};
  }
  auto target =
      textField(FieldSpec{.entry = entry, .index = index, .key = "target"});
  if (!target) {
    return tl::unexpected<Error>{target.error()};
  }
  budget.target = *target;
  auto unit =
      textField(FieldSpec{.entry = entry, .index = index, .key = "unit"});
  if (!unit) {
    return tl::unexpected<Error>{unit.error()};
  }
  budget.unit = *unit;
  if (*kind == SIZE_KIND) {
    budget.kind = BudgetKind::size;
    auto path =
        textField(FieldSpec{.entry = entry, .index = index, .key = "path"});
    if (!path) {
      return tl::unexpected<Error>{path.error()};
    }
    budget.path = *path;
    if (budget.unit != SIZE_UNIT) {
      return invalid(
          FieldProblemSpec{.index = index,
                           .key = "unit",
                           .problem = "must be \"bytes\" for a size budget"});
    }
  }
  else if (*kind == METRIC_KIND) {
    budget.kind = BudgetKind::metric;
    auto metric =
        textField(FieldSpec{.entry = entry, .index = index, .key = "metric"});
    if (!metric) {
      return tl::unexpected<Error>{metric.error()};
    }
    budget.metric = *metric;
  }
  else if (*kind == INSTRUCTIONS_KIND) {
    budget.kind = BudgetKind::instructions;
    if (budget.unit != COUNT_UNIT) {
      return invalid(FieldProblemSpec{
          .index = index,
          .key = "unit",
          .problem = R"(must be "count" for an instructions budget)"});
    }
  }
  else if (*kind == WALL_CLOCK_KIND) {
    budget.kind = BudgetKind::wallClock;
    auto metric =
        textField(FieldSpec{.entry = entry, .index = index, .key = "metric"});
    if (!metric) {
      return tl::unexpected<Error>{metric.error()};
    }
    budget.metric = *metric;
    if (budget.unit != NANOSECOND_UNIT) {
      return invalid(
          FieldProblemSpec{.index = index,
                           .key = "unit",
                           .problem =
                               R"(must be "ns" for a wall-clock budget)"});
    }
    auto alpha =
        numberField(FieldSpec{.entry = entry, .index = index, .key = "alpha"});
    if (!alpha) {
      return tl::unexpected<Error>{alpha.error()};
    }
    if (*alpha <= 0.0 || *alpha >= 1.0) {
      return invalid(
          FieldProblemSpec{.index = index,
                           .key = "alpha",
                           .problem = "must be above 0 and below 1"});
    }
    budget.alpha = *alpha;
  }
  else {
    return invalid(FieldProblemSpec{
        .index = index,
        .key = "kind",
        .problem =
            R"(must be "size", "metric", "instructions" or "wall-clock")"});
  }
  if (budget.kind == BudgetKind::size || budget.kind == BudgetKind::metric) {
    auto budgetValue =
        numberField(FieldSpec{.entry = entry, .index = index, .key = "budget"});
    if (!budgetValue) {
      return tl::unexpected<Error>{budgetValue.error()};
    }
    budget.budget = *budgetValue;
  }
  auto margin = numberField(
      FieldSpec{.entry = entry, .index = index, .key = "margin_percent"});
  if (!margin) {
    return tl::unexpected<Error>{margin.error()};
  }
  budget.marginPercent = *margin;
  auto platforms = platformsField(entry, index);
  if (!platforms) {
    return tl::unexpected<Error>{platforms.error()};
  }
  budget.platforms = *platforms;
  return budget;
}
}

bool appliesToPlatform(const Budget& budget, std::string_view platform)
{
  return std::ranges::find(budget.platforms, platform) !=
         budget.platforms.end();
}

Result<std::vector<Budget>> readBudgets(const std::filesystem::path& file)
{
  const auto text = readFile(file);
  if (!text) {
    return tl::unexpected<Error>{text.error()};
  }
  auto parsed = toml::parse(*text, file.string());
  if (parsed.failed()) {
    return fail(gate_errors::BUDGET_FILE_INVALID,
                std::string{parsed.error().description()});
  }
  const auto* node = parsed.table().get(BUDGET_ARRAY);
  const auto* entries = node == nullptr ? nullptr : node->as_array();
  if (entries == nullptr || entries->empty()) {
    return fail(gate_errors::BUDGET_FILE_INVALID,
                "no [[budget]] entries in " + file.string());
  }
  auto budgets = std::vector<Budget>{};
  for (const auto& element : *entries) {
    const auto* entry = element.as_table();
    if (entry == nullptr) {
      return fail(gate_errors::BUDGET_FILE_INVALID,
                  "every [[budget]] entry must be a table");
    }
    auto budget = parseEntry(*entry, budgets.size());
    if (!budget) {
      return tl::unexpected<Error>{budget.error()};
    }
    if (std::ranges::any_of(budgets, [&budget](const Budget& other) {
          return other.name == budget->name;
        })) {
      return fail(gate_errors::BUDGET_FILE_INVALID,
                  "duplicate budget name " + budget->name);
    }
    budgets.push_back(*budget);
  }
  return budgets;
}
}
