#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fontconfig-backend.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <vector>

extern "C" void nacar_fake_fontconfig_fail(const char* mode);

namespace
{
using nacar::is;
using nacar::Result;
using nacar::text::fonts::FallbackQuery;
using nacar::text::fonts::FontDiscovery;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::FontQuery;
using nacar::text::fonts::openFontconfigFrom;
using nacar::text_errors::BACKEND_UNAVAILABLE;

class FailureMode
{
public:
  explicit FailureMode(const char* mode) { nacar_fake_fontconfig_fail(mode); }

  ~FailureMode() { nacar_fake_fontconfig_fail(nullptr); }

  FailureMode(const FailureMode&) = delete;
  FailureMode& operator=(const FailureMode&) = delete;
  FailureMode(FailureMode&&) = delete;
  FailureMode& operator=(FailureMode&&) = delete;
};

enum class Probe : std::uint8_t
{
  system,
  find,
  fallback
};

struct Failure
{
  const char* mode;
  Probe probe;
  const char* locale;
  const char* detail;
};

inline constexpr auto FAILURES = std::array<Failure, 21>{
    Failure{.mode = "FcConfigGetCurrent",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcConfigGetCurrent returned no configuration"},
    Failure{.mode = "FcPatternCreate",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcPatternCreate returned null"},
    Failure{.mode = "FcPatternAddString:family",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcPatternAddString failed"},
    Failure{.mode = "FcPatternAddString:lang",
            .probe = Probe::fallback,
            .locale = "ja",
            .detail = "FcPatternAddString failed"},
    Failure{.mode = "FcPatternAddInteger:weight",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcPatternAddInteger failed for weight"},
    Failure{.mode = "FcPatternAddInteger:slant",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcPatternAddInteger failed for slant"},
    Failure{.mode = "FcPatternAddInteger:width",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcPatternAddInteger failed for width"},
    Failure{.mode = "FcWeightFromOpenType",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcPatternAddInteger failed for weight"},
    Failure{.mode = "FcFontMatch",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcFontMatch returned no pattern"},
    Failure{.mode = "FcPatternGetString:file",
            .probe = Probe::system,
            .locale = "",
            .detail = "the matched font has no file"},
    Failure{.mode = "FcPatternGetInteger:index",
            .probe = Probe::system,
            .locale = "",
            .detail = "the matched font has no face index"},
    Failure{.mode = "FcCharSetCreate",
            .probe = Probe::fallback,
            .locale = "",
            .detail = "FcCharSetCreate returned null"},
    Failure{.mode = "FcCharSetAddChar",
            .probe = Probe::fallback,
            .locale = "",
            .detail = "FcCharSetAddChar failed"},
    Failure{.mode = "FcPatternAddCharSet",
            .probe = Probe::fallback,
            .locale = "",
            .detail = "FcPatternAddCharSet failed"},
    Failure{.mode = "FcFontSort",
            .probe = Probe::fallback,
            .locale = "",
            .detail = "FcFontSort returned no set"},
    Failure{.mode = "FcPatternCreate",
            .probe = Probe::fallback,
            .locale = "",
            .detail = "FcPatternCreate returned null"},
    Failure{.mode = "FcPatternGetString:family",
            .probe = Probe::find,
            .locale = "",
            .detail = "the best match has a different family name"},
    Failure{.mode = "FcPatternAddInteger:slant",
            .probe = Probe::find,
            .locale = "",
            .detail = "FcPatternAddInteger failed for slant"},
    Failure{.mode = "FcPatternAddString:family",
            .probe = Probe::find,
            .locale = "",
            .detail = "FcPatternAddString failed"},
    Failure{.mode = "FcFontMatch",
            .probe = Probe::find,
            .locale = "",
            .detail = "FcFontMatch returned no pattern"},
    Failure{.mode = "FcPatternGetInteger:index",
            .probe = Probe::find,
            .locale = "",
            .detail = "the matched font has no face index"},
};

Result<void> probe(FontDiscovery& fonts, Probe kind, const char* locale)
{
  auto file = FontFile{};
  if (kind == Probe::system) {
    return fonts.systemUiFont(FontQuery{.locale = locale}, file);
  }
  if (kind == Probe::find) {
    return fonts.findFont(FontQuery{.family = "Fake Sans", .locale = locale},
                          file);
  }
  const auto points = std::vector<char32_t>{U'A'};
  auto files = std::vector<FontFile>{};
  return fonts.fallbackFonts(FallbackQuery{.locale = locale,
                                           .codePoints = points},
                             files);
}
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

TEST_CASE("the fake fontconfig answers system, find and fallback queries")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  auto file = FontFile{};
  REQUIRE(fonts.systemUiFont(FontQuery{}, file).has_value());
  CHECK(file.path == "/fake/fonts/sans.ttf");
  CHECK(file.faceIndex == 0);

  REQUIRE(fonts.findFont(FontQuery{.family = "Fake Serif"}, file).has_value());
  CHECK(file.path == "/fake/fonts/serif.ttc");
  CHECK(file.faceIndex == 2);

  const auto italic =
      fonts.findFont(FontQuery{.family = "Fake Sans",
                               .slant = nacar::text::fonts::Slant::italic},
                     file);
  CHECK(italic.has_value());
  const auto oblique =
      fonts.findFont(FontQuery{.family = "Fake Sans",
                               .slant = nacar::text::fonts::Slant::oblique},
                     file);
  CHECK(oblique.has_value());

  auto candidates = std::vector<FontFile>{};
  const auto points = std::vector<char32_t>{U'A'};
  REQUIRE(
      fonts
          .fallbackFonts(FallbackQuery{.locale = "ja", .codePoints = points},
                         candidates)
          .has_value());
  CHECK(candidates.size() == 2);
}

TEST_CASE("each failing fontconfig call is reported with that call's name")
{
  for (const auto& failure : FAILURES) {
    CAPTURE(failure.mode, failure.detail);
    const auto mode = FailureMode{failure.mode};
    auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};

    const auto result = probe(fonts, failure.probe, failure.locale);

    REQUIRE(!result.has_value());
    CHECK(result.error().detail == failure.detail);
  }
}

TEST_CASE("a font without a file or a duplicate font is handled by the backend")
{
  auto backend = openFontconfigFrom(NACAR_FAKE_FONTCONFIG);
  REQUIRE(backend->open().has_value());
  const auto points = std::vector<char32_t>{U'A'};
  const auto request = FallbackQuery{.codePoints = points};

  {
    const auto mode = FailureMode{"FcPatternGetString:file"};
    auto files = std::vector<FontFile>{};
    REQUIRE(backend->fallbackFonts(request, files).has_value());
    CHECK(files.empty());
  }
  {
    const auto mode = FailureMode{"FcFontSort:duplicate"};
    auto files = std::vector<FontFile>{};
    REQUIRE(backend->fallbackFonts(request, files).has_value());
    CHECK(files.size() == 2);
  }
}
