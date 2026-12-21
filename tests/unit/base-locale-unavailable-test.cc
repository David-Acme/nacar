#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>

TEST_CASE("the system locale formatter is backend-unavailable on this platform")
{
  const auto formatter = nacar::openSystemLocaleFormatter();
  REQUIRE(!formatter.has_value());
  CHECK(
      nacar::is(formatter.error(), nacar::locale_errors::BACKEND_UNAVAILABLE));
}

TEST_CASE("the invariant locale formatter opens without the system library")
{
  CHECK(nacar::openInvariantLocaleFormatter().backendName() == "invariant");
}
