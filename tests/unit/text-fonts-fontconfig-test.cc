#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fontconfig-backend.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <array>
#include <bit>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <dlfcn.h>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <utility>
#include <vector>

extern "C" void nacar_fake_fontconfig_fail(const char* mode);
extern "C" void nacar_fake_fontconfig_reset();
extern "C" int nacar_fake_fontconfig_count(const char* function);
extern "C" int nacar_fake_fontconfig_live();

namespace
{
using nacar::is;
using nacar::Result;
using nacar::text::fonts::FallbackQuery;
using nacar::text::fonts::FontDiscovery;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::FontQuery;
using nacar::text::fonts::openFontconfigFrom;
using nacar::text::fonts::REGULAR_STRETCH;
using nacar::text::fonts::REGULAR_WEIGHT;
using nacar::text::fonts::Slant;
using nacar::text_errors::BACKEND_UNAVAILABLE;
using nacar::text_errors::NO_MATCH;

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
    Failure{.mode = "FcInitLoadConfigAndFonts",
            .probe = Probe::system,
            .locale = "",
            .detail = "FcInitLoadConfigAndFonts returned no configuration"},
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

FontQuery familyQuery(std::string family)
{
  return FontQuery{.family = std::move(family),
                   .locale = {},
                   .weight = REGULAR_WEIGHT,
                   .slant = Slant::upright,
                   .stretch = REGULAR_STRETCH};
}

struct ProbeSpec
{
  FontDiscovery& fonts;
  Probe kind;
  const char* locale;
};

Result<void> probe(ProbeSpec spec)
{
  auto file = FontFile{};
  if (spec.kind == Probe::system) {
    auto query = familyQuery("");
    query.locale = spec.locale;
    return spec.fonts.systemUiFont(query, file);
  }
  if (spec.kind == Probe::find) {
    auto query = familyQuery("Fake Sans");
    query.locale = spec.locale;
    return spec.fonts.findFont(query, file);
  }
  const auto points = std::vector<char32_t>{U'A'};
  auto files = std::vector<FontFile>{};
  return spec.fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                                .locale = spec.locale,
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

  const auto result = fonts.findFont(familyQuery("Sans"), file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), BACKEND_UNAVAILABLE));
  CHECK(result.error().detail ==
        "missing fontconfig symbol FcInitLoadConfigAndFonts");
}

TEST_CASE("the fake fontconfig answers system, find and fallback queries")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  auto file = FontFile{};
  REQUIRE(fonts.systemUiFont(FontQuery{}, file).has_value());
  CHECK(file.path == "/fake/fonts/sans.ttf");
  CHECK(file.faceIndex == 0);

  REQUIRE(fonts.findFont(familyQuery("Fake Serif"), file).has_value());
  CHECK(file.path == "/fake/fonts/serif.ttc");
  CHECK(file.faceIndex == 2);

  auto italic = familyQuery("Fake Sans");
  italic.slant = Slant::italic;
  CHECK(fonts.findFont(italic, file).has_value());
  auto oblique = familyQuery("Fake Sans");
  oblique.slant = Slant::oblique;
  CHECK(fonts.findFont(oblique, file).has_value());

  auto candidates = std::vector<FontFile>{};
  const auto points = std::vector<char32_t>{U'A'};
  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = {},
                                           .locale = "ja",
                                           .codePoints = points},
                             candidates)
              .has_value());
  REQUIRE(candidates.size() == 1);
  CHECK(candidates[0].path == "/fake/fonts/sans.ttf");
}

TEST_CASE("each failing fontconfig call is reported with that call's name")
{
  for (const auto& failure : FAILURES) {
    CAPTURE(failure.mode, failure.detail);
    const auto mode = FailureMode{failure.mode};
    auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};

    const auto result = probe(ProbeSpec{.fonts = fonts,
                                        .kind = failure.probe,
                                        .locale = failure.locale});

    REQUIRE(!result.has_value());
    CHECK(result.error().detail == failure.detail);
  }
}

TEST_CASE("a font without a file, a charset or a duplicate is skipped by the "
          "backend")
{
  auto backend = openFontconfigFrom(NACAR_FAKE_FONTCONFIG);
  REQUIRE(backend->open().has_value());
  const auto points = std::vector<char32_t>{U'A'};
  const auto request =
      FallbackQuery{.primaryFamily = {}, .locale = {}, .codePoints = points};

  {
    const auto mode = FailureMode{"FcPatternGetString:file"};
    auto files = std::vector<FontFile>{};
    REQUIRE(backend->fallbackFonts(request, files).has_value());
    CHECK(files.empty());
  }
  {
    const auto mode = FailureMode{"FcPatternGetCharSet"};
    auto files = std::vector<FontFile>{};
    REQUIRE(backend->fallbackFonts(request, files).has_value());
    CHECK(files.empty());
  }
  {
    const auto mode = FailureMode{"FcFontSort:duplicate"};
    auto files = std::vector<FontFile>{};
    REQUIRE(backend->fallbackFonts(request, files).has_value());
    REQUIRE(files.size() == 1);
    CHECK(files[0].path == "/fake/fonts/sans.ttf");
  }
}

TEST_CASE("a fallback candidate that covers no requested code point is dropped")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  const auto points = std::vector<char32_t>{U'\u4E00'};
  auto candidates = std::vector<FontFile>{};

  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = {},
                                           .locale = {},
                                           .codePoints = points},
                             candidates)
              .has_value());
  REQUIRE(candidates.size() == 1);
  CHECK(candidates[0].path == "/fake/fonts/symbols.ttf");
  CHECK(candidates[0].faceIndex == 0);
}

TEST_CASE("a fallback candidate is kept only for a code point no earlier "
          "candidate covers")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  const auto points = std::vector<char32_t>{U'A'};
  auto candidates = std::vector<FontFile>{};

  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = {},
                                           .locale = {},
                                           .codePoints = points},
                             candidates)
              .has_value());
  REQUIRE(candidates.size() == 1);
  CHECK(candidates[0].path == "/fake/fonts/sans.ttf");
}

TEST_CASE("a fallback candidate covering a later code point is kept after a "
          "candidate that adds nothing")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  const auto points = std::vector<char32_t>{U'A', U'\u4E00'};
  auto candidates = std::vector<FontFile>{};

  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = {},
                                           .locale = {},
                                           .codePoints = points},
                             candidates)
              .has_value());
  REQUIRE(candidates.size() == 2);
  CHECK(candidates[0].path == "/fake/fonts/sans.ttf");
  CHECK(candidates[1].path == "/fake/fonts/symbols.ttf");
}

TEST_CASE("a fallback query that no candidate covers is reported as no match")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  const auto points = std::vector<char32_t>{U'\u05D0'};
  auto candidates = std::vector<FontFile>{};

  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                                        .locale = {},
                                                        .codePoints = points},
                                          candidates);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), NO_MATCH));
  CHECK(candidates.empty());
}

TEST_CASE("a fontconfig without FcCharSetHasChar is reported with that "
          "symbol's name")
{
  auto fonts = FontDiscovery{
      openFontconfigFrom(NACAR_FAKE_FONTCONFIG_NO_CHARSET_HAS_CHAR)};
  auto file = FontFile{};

  const auto result = fonts.systemUiFont(FontQuery{}, file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), BACKEND_UNAVAILABLE));
  CHECK(result.error().detail == "missing fontconfig symbol FcCharSetHasChar");
}

TEST_CASE("the backend uses a private configuration and never calls FcFini")
{
  nacar_fake_fontconfig_reset();
  {
    auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
    auto file = FontFile{};
    REQUIRE(fonts.findFont(familyQuery("Fake Sans"), file).has_value());
    REQUIRE(fonts.systemUiFont(FontQuery{}, file).has_value());
  }

  CHECK(nacar_fake_fontconfig_count("FcFini") == 0);
  CHECK(nacar_fake_fontconfig_count("FcConfigGetCurrent") == 0);
  CHECK(nacar_fake_fontconfig_count("FcInitLoadConfigAndFonts") == 1);
  CHECK(nacar_fake_fontconfig_count("FcConfigDestroy") == 1);
  CHECK(nacar_fake_fontconfig_count("FcConfigSetDefaultSubstitute") >= 1);
  CHECK(nacar_fake_fontconfig_count("FcDefaultSubstitute") == 0);
  CHECK(nacar_fake_fontconfig_count("nullReferences") == 0);
  CHECK(nacar_fake_fontconfig_count("FcInitOther") == 0);
  CHECK(nacar_fake_fontconfig_count("stale") == 0);
  CHECK(nacar_fake_fontconfig_live() == 0);
}

TEST_CASE("a fontconfig without FcConfigSetDefaultSubstitute falls back to "
          "FcDefaultSubstitute")
{
  using CountFn = int (*)(const char*);
  using ResetFn = void (*)();
  auto* library = dlopen(NACAR_FAKE_FONTCONFIG_LEGACY, RTLD_NOW | RTLD_LOCAL);
  REQUIRE(library != nullptr);
  const auto count = std::bit_cast<CountFn>(std::bit_cast<std::uintptr_t>(
      dlsym(library, "nacar_fake_fontconfig_count")));
  const auto reset = std::bit_cast<ResetFn>(std::bit_cast<std::uintptr_t>(
      dlsym(library, "nacar_fake_fontconfig_reset")));
  REQUIRE(count != nullptr);
  REQUIRE(reset != nullptr);
  CHECK(dlsym(library, "FcConfigSetDefaultSubstitute") == nullptr);

  reset();
  {
    auto fonts =
        FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG_LEGACY)};
    auto file = FontFile{};
    REQUIRE(fonts.findFont(familyQuery("Fake Sans"), file).has_value());
    REQUIRE(fonts.systemUiFont(FontQuery{}, file).has_value());
  }
  CHECK(count("FcDefaultSubstitute") >= 1);
  CHECK(count("FcConfigGetCurrent") == 0);
  CHECK(count("FcFini") == 0);
  CHECK(count("FcInitOther") == 0);
  CHECK(count("FcConfigDestroy") == 1);
  CHECK(count("stale") == 0);
  dlclose(library);
}

TEST_CASE("two fontconfig backends keep their configurations apart")
{
  nacar_fake_fontconfig_reset();
  auto first = std::make_unique<FontDiscovery>(
      openFontconfigFrom(NACAR_FAKE_FONTCONFIG));
  auto second = std::make_unique<FontDiscovery>(
      openFontconfigFrom(NACAR_FAKE_FONTCONFIG));
  auto file = FontFile{};
  REQUIRE(first->findFont(familyQuery("Fake Sans"), file).has_value());
  REQUIRE(second->findFont(familyQuery("Fake Sans"), file).has_value());
  CHECK(nacar_fake_fontconfig_live() == 2);

  first.reset();
  CHECK(nacar_fake_fontconfig_count("FcConfigDestroy") == 1);
  REQUIRE(second->findFont(familyQuery("Fake Serif"), file).has_value());
  CHECK(file.path == "/fake/fonts/serif.ttc");

  second.reset();
  CHECK(nacar_fake_fontconfig_count("FcConfigDestroy") == 2);
  CHECK(nacar_fake_fontconfig_count("stale") == 0);
  CHECK(nacar_fake_fontconfig_count("FcFini") == 0);
  CHECK(nacar_fake_fontconfig_live() == 0);
}

TEST_CASE("a bold named instance of a variable font keeps its instance number")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  auto file = FontFile{};
  auto query = familyQuery("Fake Variable");
  query.weight = 700;

  REQUIRE(fonts.findFont(query, file).has_value());

  CHECK(file.path == NACAR_FAKE_VARIABLE_FONT);
  CHECK(file.faceIndex == 0);
  CHECK(file.namedInstance == 2);
  CHECK(file.axisCount == 0);
}

TEST_CASE("a black named instance of a variable font keeps its instance number")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  auto file = FontFile{};
  auto query = familyQuery("Fake Variable");
  query.weight = 900;

  REQUIRE(fonts.findFont(query, file).has_value());

  CHECK(file.path == NACAR_FAKE_VARIABLE_FONT);
  CHECK(file.faceIndex == 0);
  CHECK(file.namedInstance == 3);
}

TEST_CASE("a variable pattern without an instance selects the default instance")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  auto file = FontFile{};
  auto query = familyQuery("Fake Variable");
  query.weight = REGULAR_WEIGHT;

  REQUIRE(fonts.findFont(query, file).has_value());

  CHECK(file.path == NACAR_FAKE_VARIABLE_FONT);
  CHECK(file.faceIndex == 0);
  CHECK(file.namedInstance == 0);
}

TEST_CASE("a reused font file takes the instance of the latest match")
{
  auto fonts = FontDiscovery{openFontconfigFrom(NACAR_FAKE_FONTCONFIG)};
  auto file = FontFile{};
  auto bold = familyQuery("Fake Variable");
  bold.weight = 700;
  REQUIRE(fonts.findFont(bold, file).has_value());
  REQUIRE(file.namedInstance == 2);

  REQUIRE(fonts.findFont(familyQuery("Fake Serif"), file).has_value());

  CHECK(file.path == "/fake/fonts/serif.ttc");
  CHECK(file.faceIndex == 2);
  CHECK(file.namedInstance == 0);
}
