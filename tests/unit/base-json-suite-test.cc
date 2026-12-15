#include "jsonTestSuiteFiles.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nacar/base/json/json.hxx>
#include <string_view>

namespace
{
std::string_view textOf(const nacar::test::EmbeddedFile& file)
{
  return {reinterpret_cast<const char*>(file.bytes.data()), file.bytes.size()};
}
}

TEST_CASE("the curated JSONTestSuite subset is present")
{
  const auto files = nacar::test::jsonTestSuiteFiles();
  CHECK(files.size() >= 90);
  CHECK(files.size() == NACAR_JSON_SUITE_COUNT);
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
