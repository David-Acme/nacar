#include "gates/benchmark-manifest.hxx"

#include "gates/budget-math.hxx"
#include "gates/file-tree.hxx"
#include "gates/gate-errors.hxx"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::gates
{
Result<std::vector<Benchmark>> readManifest(const std::filesystem::path& root,
                                            const std::filesystem::path& file)
{
  const auto text = readFile(file);
  if (!text) {
    return fail(gate_errors::BUILD_MISSING, file.string());
  }
  auto benchmarks = std::vector<Benchmark>{};
  for (const auto line : splitFields(*text, '\n')) {
    if (line.empty()) {
      continue;
    }
    const auto fields = splitFields(line, '|');
    auto path = std::filesystem::path{std::string{fields[0]}};
    if (path.is_relative()) {
      path = root / path;
    }
    auto benchmark = Benchmark{.name = path.filename().string(),
                               .path = path,
                               .arguments = {},
                               .metrics = {}};
    for (const auto argument :
         std::ranges::subrange(fields.begin() + 1, fields.end())) {
      benchmark.arguments.emplace_back(argument);
    }
    benchmarks.push_back(std::move(benchmark));
  }
  return benchmarks;
}
}
