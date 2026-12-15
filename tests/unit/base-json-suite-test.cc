#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <nacar/base/json/json.hxx>
#include <string>
#include <vector>

namespace
{
namespace fs = std::filesystem;

std::string readFile(const fs::path& path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  return std::string{std::istreambuf_iterator<char>{stream},
                     std::istreambuf_iterator<char>{}};
}

std::vector<fs::path> suiteFiles()
{
  auto files = std::vector<fs::path>{};
  for (const auto& entry : fs::directory_iterator{NACAR_JSON_SUITE_DIR}) {
    files.push_back(entry.path());
  }
  std::ranges::sort(files);
  return files;
}
}

TEST_CASE("the curated JSONTestSuite subset is present")
{
  CHECK(suiteFiles().size() >= 90);
}

TEST_CASE("every y_ file of the curated JSONTestSuite subset parses")
{
  for (const auto& path : suiteFiles()) {
    const auto name = path.filename().string();
    if (name.starts_with("y_")) {
      CAPTURE(name);
      CHECK(nacar::json::parse(readFile(path)).has_value());
    }
  }
}

TEST_CASE("every n_ file of the curated JSONTestSuite subset is rejected")
{
  for (const auto& path : suiteFiles()) {
    const auto name = path.filename().string();
    if (name.starts_with("n_")) {
      CAPTURE(name);
      CHECK(!(nacar::json::parse(readFile(path)).has_value()));
    }
  }
}

TEST_CASE(
    "every i_ file of the curated JSONTestSuite subset gets a definite answer")
{
  for (const auto& path : suiteFiles()) {
    const auto name = path.filename().string();
    if (name.starts_with("i_")) {
      CAPTURE(name);
      const auto result = nacar::json::parse(readFile(path));
      CHECK((result.has_value() || result.error().definition != nullptr));
    }
  }
}
