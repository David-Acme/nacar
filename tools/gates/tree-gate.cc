#include "tree-gate.hxx"

#include "abi-gate.hxx"
#include "banned-gate.hxx"
#include "comments-gate.hxx"
#include "deps-gate.hxx"
#include "file-tree.hxx"
#include "gate-errors.hxx"
#include "layout-gate.hxx"
#include "log-content-gate.hxx"
#include "violation.hxx"

#include <algorithm>
#include <array>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto GATES =
    std::array<std::string_view, 6>{"comments",    "banned", "layout",
                                    "log-content", "abi",    "deps"};

std::vector<Violation> checkWith(std::string_view gate, std::string_view path,
                                 std::string_view text)
{
  if (gate == "comments") {
    return checkComments(path, text);
  }
  if (gate == "banned") {
    return checkBanned(path, text);
  }
  if (gate == "log-content") {
    return checkLogContent(path, text);
  }
  return checkLayout(path, text);
}
}

bool isKnownGate(std::string_view gate)
{
  return std::ranges::find(GATES, gate) != GATES.end();
}

Result<std::vector<Violation>> checkTree(std::string_view gate,
                                         const std::filesystem::path& root)
{
  if (!isKnownGate(gate)) {
    return fail(gate_errors::UNKNOWN_GATE, std::string{gate});
  }
  if (gate == "abi") {
    return checkAbiTree(root);
  }
  if (gate == "deps") {
    return checkDeps(root);
  }
  const auto files = listFiles(root);
  if (!files) {
    return tl::unexpected<Error>{files.error()};
  }
  auto violations = std::vector<Violation>{};
  for (const auto& file : *files) {
    const auto text = readFile(root / file);
    if (!text) {
      violations.push_back(
          Violation{.path = file, .line = 0, .message = "file cannot be read"});
      continue;
    }
    const auto found = checkWith(gate, file, *text);
    violations.insert(violations.end(), found.begin(), found.end());
  }
  return violations;
}
}
