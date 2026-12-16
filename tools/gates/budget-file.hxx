#pragma once

#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
enum class BudgetKind : std::uint8_t
{
  size,
  metric,
  instructions,
  wallClock,
};

struct Budget
{
  std::string name;
  std::string spec;
  BudgetKind kind = BudgetKind::size;
  std::string target;
  std::string path;
  std::string metric;
  std::string unit;
  double budget = 0.0;
  double marginPercent = 0.0;
  double alpha = 0.0;
  std::vector<std::string> platforms;
};

Result<std::vector<Budget>> readBudgets(const std::filesystem::path& file);
bool appliesToPlatform(const Budget& budget, std::string_view platform);
}
