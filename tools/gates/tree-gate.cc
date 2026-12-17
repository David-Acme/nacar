#include "gates/tree-gate.hxx"

#include "gates/abi-gate.hxx"
#include "gates/banned-gate.hxx"
#include "gates/comments-gate.hxx"
#include "gates/deps-gate.hxx"
#include "gates/file-tree.hxx"
#include "gates/gate-errors.hxx"
#include "gates/includes-gate.hxx"
#include "gates/layout-gate.hxx"
#include "gates/licenses-gate.hxx"
#include "gates/log-content-gate.hxx"
#include "gates/violation.hxx"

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
    std::array<std::string_view, 8>{"comments",    "banned",   "layout",
                                    "log-content", "licenses", "abi",
                                    "deps",        "includes"};

struct GateCheckSpec
{
  std::string_view gate;
  std::string_view path;
  std::string_view text;
};

std::vector<Violation> checkWith(GateCheckSpec spec)
{
  if (spec.gate == "comments") {
    return checkComments(spec.path, spec.text);
  }
  if (spec.gate == "banned") {
    return checkBanned(spec.path, spec.text);
  }
  if (spec.gate == "log-content") {
    return checkLogContent(spec.path, spec.text);
  }
  return checkLayout(spec.path, spec.text);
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
  if (gate == "licenses") {
    return checkLicenses(root);
  }
  if (gate == "abi") {
    return checkAbiTree(root);
  }
  if (gate == "deps") {
    return checkDeps(root);
  }
  if (gate == "includes") {
    return checkIncludesTree(root);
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
    const auto found =
        checkWith(GateCheckSpec{.gate = gate, .path = file, .text = *text});
    violations.insert(violations.end(), found.begin(), found.end());
  }
  return violations;
}
}
