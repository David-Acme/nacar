#include "gates/budget-file.hxx"
#include "gates/gate-errors.hxx"
#include "scratch-directory.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::gates::BudgetKind;
using nacar::gates::readBudgets;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::writeFile;

constexpr auto SIZE_ENTRY = std::string_view{R"toml(
[[budget]]
name = "size-cli"
spec = "provisional"
kind = "size"
target = "nacar"
path = "tools/cli/nacar"
unit = "bytes"
budget = 321816
margin_percent = 20
platforms = ["linux"]
)toml"};

constexpr auto METRIC_ENTRY = std::string_view{R"toml(
[[budget]]
name = "hot-bytes"
spec = "section 22"
kind = "metric"
target = "nacar-bench-scene"
metric = "hot-bytes-per-node"
unit = "bytes"
budget = 96
margin_percent = 0
platforms = ["linux", "macos"]
)toml"};

nacar::Result<std::vector<nacar::gates::Budget>>
readText(const ScratchDirectory& scratch, std::string_view text)
{
  writeFile(scratch.path() / "budgets.toml", text);
  return readBudgets(scratch.path() / "budgets.toml");
}
}

TEST_CASE("A size entry is read with its path, budget, margin and platform")
{
  const auto scratch = ScratchDirectory{};
  const auto budgets = readText(scratch, SIZE_ENTRY);
  REQUIRE(budgets.has_value());
  REQUIRE(budgets->size() == 1U);
  const auto& budget = (*budgets)[0];
  CHECK(budget.name == "size-cli");
  CHECK(budget.kind == BudgetKind::size);
  CHECK(budget.target == "nacar");
  CHECK(budget.path == "tools/cli/nacar");
  CHECK(budget.budget == 321816.0);
  CHECK(budget.marginPercent == 20.0);
  REQUIRE(budget.platforms.size() == 1U);
  CHECK(budget.platforms[0] == "linux");
}

TEST_CASE("A metric entry is read with its benchmark, metric and unit")
{
  const auto scratch = ScratchDirectory{};
  const auto budgets = readText(scratch, METRIC_ENTRY);
  REQUIRE(budgets.has_value());
  const auto& budget = (*budgets)[0];
  CHECK(budget.kind == BudgetKind::metric);
  CHECK(budget.target == "nacar-bench-scene");
  CHECK(budget.metric == "hot-bytes-per-node");
  CHECK(budget.unit == "bytes");
  CHECK(budget.platforms.size() == 2U);
}

TEST_CASE("A budgets file without a budget entry is rejected")
{
  const auto scratch = ScratchDirectory{};
  const auto budgets = readText(scratch, "title = \"none\"\n");
  REQUIRE_FALSE(budgets.has_value());
  CHECK(nacar::is(budgets.error(), nacar::gate_errors::BUDGET_FILE_INVALID));
}

TEST_CASE("A budgets file that is not TOML is rejected")
{
  const auto scratch = ScratchDirectory{};
  const auto budgets = readText(scratch, "[[budget\nname = \n");
  REQUIRE_FALSE(budgets.has_value());
  CHECK(nacar::is(budgets.error(), nacar::gate_errors::BUDGET_FILE_INVALID));
}

TEST_CASE("A budget entry without a kind is rejected")
{
  const auto scratch = ScratchDirectory{};
  auto text = std::string{SIZE_ENTRY};
  text.replace(text.find("kind = \"size\"\n"),
               std::string_view{"kind = \"size\"\n"}.size(), "");
  const auto budgets = readText(scratch, text);
  REQUIRE_FALSE(budgets.has_value());
  CHECK(nacar::is(budgets.error(), nacar::gate_errors::BUDGET_FILE_INVALID));
}

TEST_CASE("A size entry whose unit is not bytes is rejected")
{
  const auto scratch = ScratchDirectory{};
  auto text = std::string{SIZE_ENTRY};
  text.replace(text.find("\"bytes\""), std::string_view{"\"bytes\""}.size(),
               "\"ms\"");
  CHECK_FALSE(readText(scratch, text).has_value());
}

TEST_CASE("A negative budget is rejected")
{
  const auto scratch = ScratchDirectory{};
  auto text = std::string{SIZE_ENTRY};
  text.replace(text.find("321816"), 6, "-1");
  CHECK_FALSE(readText(scratch, text).has_value());
}

TEST_CASE("An unknown platform name is rejected")
{
  const auto scratch = ScratchDirectory{};
  auto text = std::string{SIZE_ENTRY};
  text.replace(text.find("\"linux\""), 7, "\"plan9\"");
  CHECK_FALSE(readText(scratch, text).has_value());
}

TEST_CASE("Two entries with the same name are rejected")
{
  const auto scratch = ScratchDirectory{};
  const auto budgets =
      readText(scratch, std::string{SIZE_ENTRY} + std::string{SIZE_ENTRY});
  REQUIRE_FALSE(budgets.has_value());
  CHECK(nacar::is(budgets.error(), nacar::gate_errors::BUDGET_FILE_INVALID));
}

TEST_CASE("A budgets file that cannot be read is an error")
{
  const auto scratch = ScratchDirectory{};
  CHECK_FALSE(readBudgets(scratch.path() / "absent.toml").has_value());
}
