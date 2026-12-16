#include "gates/report.hxx"

#include "gates/budget-math.hxx"
#include "gates/file-tree.hxx"

#include <cstddef>
#include <filesystem>
#include <fmt/base.h>
#include <fmt/format.h>
#include <string>
#include <string_view>

namespace nacar::gates
{
namespace
{
constexpr auto LOAD_AVERAGE_FILE = std::string_view{"/proc/loadavg"};
constexpr auto LOAD_FIELDS = std::size_t{3};
}

std::string loadAverage()
{
  const auto text =
      readFile(std::filesystem::path{std::string{LOAD_AVERAGE_FILE}});
  if (!text) {
    return "unknown";
  }
  const auto fields = splitFields(*text, ' ');
  auto load = std::string{};
  for (auto index = std::size_t{0};
       index < LOAD_FIELDS && index < fields.size(); ++index) {
    load += (index == 0U ? "" : " ") + std::string{fields[index]};
  }
  return load;
}

void printRow(const Row& row)
{
  fmt::print("  {:<34}{:<8}{:>16}{:>16}{:>16}  {}\n", row.metric, row.unit,
             row.measured, row.budget, row.limit, row.status);
}
}
