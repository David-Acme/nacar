#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>

namespace
{
constexpr nacar::ErrorDefinition FIRST_ERROR{.code = "test.first",
                                             .message = "First failure"};
constexpr nacar::ErrorDefinition SECOND_ERROR{.code = "test.second",
                                              .message = "Second failure"};
}

TEST_CASE("is matches only the same error definition")
{
  const auto error = nacar::fail(FIRST_ERROR, "detail").value();

  CHECK(nacar::is(error, FIRST_ERROR));
  CHECK_FALSE(nacar::is(error, SECOND_ERROR));
}

TEST_CASE("is is false for an error without a definition")
{
  CHECK_FALSE(nacar::is(nacar::Error{}, FIRST_ERROR));
}

TEST_CASE("fail stores the definition and the detail")
{
  const auto error = nacar::fail(FIRST_ERROR, "disk full").value();

  CHECK(error.definition == &FIRST_ERROR);
  CHECK(error.detail == "disk full");
}

TEST_CASE("fail leaves the detail empty when none is given")
{
  const auto error = nacar::fail(FIRST_ERROR).value();

  CHECK(error.detail.empty());
}
