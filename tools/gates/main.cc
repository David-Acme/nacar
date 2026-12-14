#include "banned-gate.hxx"
#include "comments-gate.hxx"
#include "file-tree.hxx"
#include "layout-gate.hxx"
#include "violation.hxx"
#include <cstdlib>
#include <filesystem>
#include <fmt/base.h>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr int EXIT_CLEAN = 0;
constexpr int EXIT_VIOLATIONS = 1;
constexpr int EXIT_USAGE = 2;

bool isKnownGate(std::string_view gate)
{
  return gate == "comments" || gate == "banned" || gate == "layout";
}

std::vector<Violation> checkWith(std::string_view gate, std::string_view path,
                                 std::string_view text)
{
  if (gate == "comments") {
    return checkComments(path, text);
  }
  if (gate == "banned") {
    return checkBanned(path, text);
  }
  return checkLayout(path, text);
}

void printUsage()
{
  fmt::print(stderr, "usage: nacar-gate <comments|banned|layout> <root>\n");
}

void printViolation(const Violation& violation)
{
  if (violation.line == 0) {
    fmt::print("{}: {}\n", violation.path, violation.message);
    return;
  }
  fmt::print("{}:{}: {}\n", violation.path, violation.line, violation.message);
}

int runGate(int argc, char** argv)
{
  if (argc != 3 || !isKnownGate(argv[1])) {
    printUsage();
    return EXIT_USAGE;
  }
  const auto gate = std::string_view{argv[1]};
  const auto root = std::filesystem::path{argv[2]};
  const auto files = listFiles(root);
  if (!files) {
    fmt::print(stderr, "nacar-gate: cannot read directory {}\n", root.string());
    return EXIT_USAGE;
  }
  auto violations = std::vector<Violation>{};
  for (const auto& file : *files) {
    const auto text = readFile(root / file);
    if (!text) {
      violations.push_back(Violation{
          .path = file, .line = 0, .message = "file cannot be read"});
      continue;
    }
    const auto found = checkWith(gate, file, *text);
    violations.insert(violations.end(), found.begin(), found.end());
  }
  for (const auto& violation : violations) {
    printViolation(violation);
  }
  return violations.empty() ? EXIT_CLEAN : EXIT_VIOLATIONS;
}
}
}

int main(int argc, char** argv)
{
  return nacar::gates::runGate(argc, argv);
}
