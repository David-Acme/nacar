#include "base/locale/locale-platform.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>

namespace
{
using nacar::is;
using nacar::SystemLibraryNames;
using nacar::locale_errors::BACKEND_UNAVAILABLE;
}

TEST_CASE("a missing ICU library is reported as backend-unavailable")
{
  const auto formatter = nacar::openSystemLocaleFormatterFrom(
      SystemLibraryNames{.common = "libnacar-no-such-icuuc.so",
                         .i18n = "libnacar-no-such-icui18n.so"});
  REQUIRE(!formatter.has_value());
  CHECK(is(formatter.error(), BACKEND_UNAVAILABLE));
}

TEST_CASE("a missing ICU i18n library is reported as backend-unavailable")
{
  const auto formatter = nacar::openSystemLocaleFormatterFrom(
      SystemLibraryNames{.common = "libicuuc.so",
                         .i18n = "libnacar-no-such-icui18n.so"});
  REQUIRE(!formatter.has_value());
  CHECK(is(formatter.error(), BACKEND_UNAVAILABLE));
}

TEST_CASE(
    "a library without ICU version symbols is reported as backend-unavailable")
{
  const auto formatter = nacar::openSystemLocaleFormatterFrom(
      SystemLibraryNames{.common = "libc.so.6", .i18n = "libm.so.6"});
  REQUIRE(!formatter.has_value());
  CHECK(is(formatter.error(), BACKEND_UNAVAILABLE));
}
