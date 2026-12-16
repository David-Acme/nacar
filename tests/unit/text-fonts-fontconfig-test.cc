#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fontconfig-backend.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>

namespace
{
using nacar::is;
using nacar::fonts_errors::BACKEND_UNAVAILABLE;
using nacar::text::fonts::FontDiscovery;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::FontQuery;
using nacar::text::fonts::openFontconfigFrom;
}

TEST_CASE("a missing fontconfig library is reported as backend-unavailable")
{
  auto fonts =
      FontDiscovery{openFontconfigFrom("libnacar-no-such-fontconfig.so.1")};
  auto file = FontFile{};

  const auto result = fonts.systemUiFont(FontQuery{}, file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), BACKEND_UNAVAILABLE));
}

TEST_CASE("a library without fontconfig symbols names the first missing symbol")
{
  auto fonts = FontDiscovery{openFontconfigFrom("libc.so.6")};
  auto file = FontFile{};

  const auto result = fonts.findFont(FontQuery{.family = "Sans"}, file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), BACKEND_UNAVAILABLE));
  CHECK(result.error().detail ==
        "missing fontconfig symbol FcConfigGetCurrent");
}
