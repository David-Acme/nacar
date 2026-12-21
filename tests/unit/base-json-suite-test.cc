#include "embedded-file.hxx"
#include "jsonTestSuiteFiles.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nacar/base/json/json.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
std::string textOf(const nacar::test::EmbeddedFile& file)
{
  return std::string{file.bytes.begin(), file.bytes.end()};
}
}

TEST_CASE("the curated JSONTestSuite subset is present")
{
  CHECK(nacar::test::jsonTestSuiteFiles().size() >= 90);
}

TEST_CASE("every embedded JSONTestSuite file name is unique")
{
  auto names = std::vector<std::string_view>{};
  for (const auto& file : nacar::test::jsonTestSuiteFiles()) {
    names.push_back(file.name);
  }
  std::ranges::sort(names);
  CHECK(std::ranges::adjacent_find(names) == names.end());
}

TEST_CASE("every y_ file of the curated JSONTestSuite subset parses")
{
  for (const auto& file : nacar::test::jsonTestSuiteFiles()) {
    if (file.name.starts_with("y_")) {
      CAPTURE(file.name);
      CHECK(nacar::json::parse(textOf(file)).has_value());
    }
  }
}

TEST_CASE("every n_ file of the curated JSONTestSuite subset is rejected")
{
  for (const auto& file : nacar::test::jsonTestSuiteFiles()) {
    if (file.name.starts_with("n_")) {
      CAPTURE(file.name);
      CHECK(!(nacar::json::parse(textOf(file)).has_value()));
    }
  }
}

TEST_CASE(
    "every i_ file of the curated JSONTestSuite subset gets a definite answer")
{
  for (const auto& file : nacar::test::jsonTestSuiteFiles()) {
    if (file.name.starts_with("i_")) {
      CAPTURE(file.name);
      const auto result = nacar::json::parse(textOf(file));
      CHECK((result.has_value() || result.error().definition != nullptr));
    }
  }
}
