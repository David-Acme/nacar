#include "gates/tree-gate.hxx"
#include "gates/violation.hxx"

#include <filesystem>
#include <fmt/base.h>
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

int runGate(int argc, char* const* argv)
{
  if (argc != 3) {
    fmt::print(stderr, "usage: nacar-gate "
                       "<comments|banned|layout|log-content|abi|deps|includes> "
                       "<root>\n");
    return EXIT_USAGE;
  }
  const auto result = checkTree(argv[1], std::filesystem::path{argv[2]});
  if (!result) {
    fmt::print(stderr, "nacar-gate: {}: {}\n",
               result.error().definition->message, result.error().detail);
    return EXIT_USAGE;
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
