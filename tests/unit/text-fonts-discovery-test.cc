#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <bit>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{
using nacar::is;
using nacar::Result;
using nacar::text::fonts::CACHE_SLOTS;
using nacar::text::fonts::FallbackQuery;
using nacar::text::fonts::FontBackend;
using nacar::text::fonts::FontDiscovery;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::FontQuery;
using nacar::text::fonts::MAX_FALLBACK_CANDIDATES;
using nacar::text::fonts::MAX_FALLBACK_CODE_POINTS;
using nacar::text::fonts::REGULAR_STRETCH;
using nacar::text::fonts::REGULAR_WEIGHT;
using nacar::text::fonts::Slant;
using nacar::text_errors::BACKEND_UNAVAILABLE;
using nacar::text_errors::INVALID_QUERY;
using nacar::text_errors::LOOKUP_FAILED;
using nacar::text_errors::NO_MATCH;

struct FakeState
{
  int opens = 0;
  int openFailures = 0;
  int systemCalls = 0;
  int findCalls = 0;
  int fallbackCalls = 0;
  int fallbackCount = 3;
  bool returnEmpty = false;
  bool failLookups = false;
};

std::string pathFor(const FontQuery& query)
{
  return "/fake/" + query.family + "/" + std::to_string(query.weight) + "/" +
         std::to_string(static_cast<int>(query.slant)) + "/" +
         std::to_string(query.stretch) + "/" + query.locale;
}

class FakeBackend final : public FontBackend
{
public:
  explicit FakeBackend(FakeState& state) : state_{state} {}

  Result<void> open() override
  {
    ++state_.opens;
    if (state_.openFailures > 0) {
      --state_.openFailures;
      return nacar::fail(BACKEND_UNAVAILABLE, "fake library missing");
    }
    return {};
  }

  Result<void> systemUiFont(const FontQuery& query, FontFile& out) override
  {
    ++state_.systemCalls;
    return single(query, out);
  }

  Result<void> findFont(const FontQuery& query, FontFile& out) override
  {
    ++state_.findCalls;
    return single(query, out);
  }

  Result<void> fallbackFonts(const FallbackQuery& query,
                             std::vector<FontFile>& out) override
  {
    ++state_.fallbackCalls;
    if (state_.failLookups) {
      return nacar::fail(LOOKUP_FAILED, "fake lookup");
    }
    out.clear();
    if (state_.returnEmpty) {
      return {};
    }
    for (auto index = 0; index < state_.fallbackCount; ++index) {
      out.push_back(FontFile{.path = "/fake/fallback-" + std::to_string(index) +
                                     "/" + query.primaryFamily,
                             .faceIndex = static_cast<std::uint32_t>(index)});
    }
    return {};
  }

private:
  Result<void> single(const FontQuery& query, FontFile& out) const
  {
    if (state_.failLookups) {
      return nacar::fail(LOOKUP_FAILED, "fake lookup");
    }
    out = FontFile{.path = state_.returnEmpty ? "" : pathFor(query),
                   .faceIndex = static_cast<std::uint32_t>(query.weight % 3)};
    return {};
  }

  FakeState& state_;
};

FontQuery queryOf(std::string family, std::uint16_t weight = 400)
{
  return FontQuery{.family = std::move(family),
                   .locale = {},
                   .weight = weight,
                   .slant = Slant::upright,
                   .stretch = REGULAR_STRETCH};
}

std::span<const char32_t> codePointsOf(const std::vector<char32_t>& values)
{
  return values;
}

std::vector<char32_t> singleCodePoint(char32_t value)
{
  return std::vector<char32_t>{value};
}

bool isInvalidQuery(const Result<void>& result)
{
  return !result && is(result.error(), INVALID_QUERY);
}
}

TEST_CASE("a system UI font comes from the backend with its face index")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};

  const auto result = fonts.systemUiFont(FontQuery{.family = {},
                                                   .locale = {},
                                                   .weight = 700,
                                                   .slant = Slant::upright,
                                                   .stretch = REGULAR_STRETCH},
                                         file);

  REQUIRE(result.has_value());
  CHECK(file.path == pathFor(FontQuery{.family = {},
                                       .locale = {},
                                       .weight = 700,
                                       .slant = Slant::upright,
                                       .stretch = REGULAR_STRETCH}));
  CHECK(file.faceIndex == 700 % 3);
  CHECK(state.systemCalls == 1);
}

TEST_CASE("a repeated identical system UI query is answered from the cache")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto first = FontFile{};
  auto second = FontFile{};
  const auto query = FontQuery{.family = {},
                               .locale = {},
                               .weight = 500,
                               .slant = Slant::upright,
                               .stretch = REGULAR_STRETCH};

  REQUIRE(fonts.systemUiFont(query, first).has_value());
  REQUIRE(fonts.systemUiFont(query, second).has_value());

  CHECK(second.path == first.path);
  CHECK(second.faceIndex == first.faceIndex);
  CHECK(state.systemCalls == 1);
}

TEST_CASE(
    "the cache key includes the weight, so two weights do not share an entry")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto regular = FontFile{};
  auto bold = FontFile{};

  REQUIRE(fonts.findFont(queryOf("Sans", 400), regular).has_value());
  REQUIRE(fonts.findFont(queryOf("Sans", 700), bold).has_value());

  CHECK(regular.path != bold.path);
  CHECK(state.findCalls == 2);
}

TEST_CASE("a cached entry is not returned for a different query")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto alpha = FontFile{};
  auto beta = FontFile{};

  REQUIRE(fonts.findFont(queryOf("Alpha"), alpha).has_value());
  REQUIRE(fonts.findFont(queryOf("Beta"), beta).has_value());
  auto again = FontFile{};
  REQUIRE(fonts.findFont(queryOf("Alpha"), again).has_value());

  CHECK(alpha.path != beta.path);
  CHECK(again.path == alpha.path);
  CHECK(state.findCalls == 2);
}

TEST_CASE("the locale is part of the cache key")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto english = FontFile{};
  auto japanese = FontFile{};

  REQUIRE(fonts
              .systemUiFont(FontQuery{.family = {},
                                      .locale = "en-US",
                                      .weight = REGULAR_WEIGHT,
                                      .slant = Slant::upright,
                                      .stretch = REGULAR_STRETCH},
                            english)
              .has_value());
  REQUIRE(fonts
              .systemUiFont(FontQuery{.family = {},
                                      .locale = "ja-JP",
                                      .weight = REGULAR_WEIGHT,
                                      .slant = Slant::upright,
                                      .stretch = REGULAR_STRETCH},
                            japanese)
              .has_value());

  CHECK(english.path != japanese.path);
  CHECK(state.systemCalls == 2);
}

TEST_CASE("the slant and the stretch are part of the cache key")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto upright = FontFile{};
  auto italic = FontFile{};
  auto condensed = FontFile{};

  REQUIRE(fonts
              .findFont(FontQuery{.family = "Sans",
                                  .locale = {},
                                  .weight = REGULAR_WEIGHT,
                                  .slant = Slant::upright,
                                  .stretch = REGULAR_STRETCH},
                        upright)
              .has_value());
  REQUIRE(fonts
              .findFont(FontQuery{.family = "Sans",
                                  .locale = {},
                                  .weight = REGULAR_WEIGHT,
                                  .slant = Slant::italic,
                                  .stretch = REGULAR_STRETCH},
                        italic)
              .has_value());
  REQUIRE(fonts
              .findFont(FontQuery{.family = "Sans",
                                  .locale = {},
                                  .weight = REGULAR_WEIGHT,
                                  .slant = Slant::upright,
                                  .stretch = 75},
                        condensed)
              .has_value());

  CHECK(upright.path != italic.path);
  CHECK(upright.path != condensed.path);
  CHECK(state.findCalls == 3);
}

TEST_CASE("the backend is opened once, however many queries follow")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};

  REQUIRE(fonts.findFont(queryOf("One"), file).has_value());
  REQUIRE(fonts.findFont(queryOf("Two"), file).has_value());
  REQUIRE(fonts.systemUiFont(FontQuery{}, file).has_value());
  auto candidates = std::vector<FontFile>{};
  const auto points = singleCodePoint(0x41);
  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = "Sans",
                                           .locale = {},
                                           .codePoints = points},
                             candidates)
              .has_value());

  CHECK(state.opens == 1);
}

TEST_CASE(
    "a failed open is reported and the next query opens the backend again")
{
  auto state = FakeState{};
  state.openFailures = 1;
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};

  const auto first = fonts.findFont(queryOf("Sans"), file);
  REQUIRE(!first.has_value());
  CHECK(is(first.error(), BACKEND_UNAVAILABLE));
  CHECK(state.findCalls == 0);

  REQUIRE(fonts.findFont(queryOf("Sans"), file).has_value());
  CHECK(state.opens == 2);
  CHECK(state.findCalls == 1);
}

TEST_CASE("an empty path from the backend is no match, not a success")
{
  auto state = FakeState{};
  state.returnEmpty = true;
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{.path = "/keep/me", .faceIndex = 9};

  const auto result = fonts.systemUiFont(FontQuery{}, file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), NO_MATCH));
  CHECK(file.path == "/keep/me");
  CHECK(file.faceIndex == 9);
}

TEST_CASE(
    "a backend lookup error is returned and leaves the caller's result alone")
{
  auto state = FakeState{};
  state.failLookups = true;
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{.path = "/keep/me", .faceIndex = 4};

  const auto result = fonts.findFont(queryOf("Sans"), file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), LOOKUP_FAILED));
  CHECK(file.path == "/keep/me");
  CHECK(file.faceIndex == 4);
}

TEST_CASE("a fallback result keeps the backend order")
{
  auto state = FakeState{};
  state.fallbackCount = 3;
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto candidates = std::vector<FontFile>{};
  const auto points = singleCodePoint(0x05D0);

  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = "Sans",
                                                        .locale = {},
                                                        .codePoints = points},
                                          candidates);

  REQUIRE(result.has_value());
  REQUIRE(candidates.size() == 3);
  CHECK(candidates[0].path == "/fake/fallback-0/Sans");
  CHECK(candidates[1].path == "/fake/fallback-1/Sans");
  CHECK(candidates[2].path == "/fake/fallback-2/Sans");
  CHECK(candidates[2].faceIndex == 2);
}

TEST_CASE("a long fallback list is truncated to the candidate limit in order")
{
  auto state = FakeState{};
  state.fallbackCount = 20;
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto candidates = std::vector<FontFile>{};
  const auto points = singleCodePoint(0x4E00);

  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = "Sans",
                                           .locale = {},
                                           .codePoints = points},
                             candidates)
              .has_value());

  REQUIRE(candidates.size() == MAX_FALLBACK_CANDIDATES);
  CHECK(candidates.front().path == "/fake/fallback-0/Sans");
  CHECK(candidates.back().path ==
        "/fake/fallback-" + std::to_string(MAX_FALLBACK_CANDIDATES - 1) +
            "/Sans");
}

TEST_CASE("an empty fallback list is no match, not a success")
{
  auto state = FakeState{};
  state.returnEmpty = true;
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto candidates =
      std::vector<FontFile>{FontFile{.path = "/keep/me", .faceIndex = 0}};
  const auto points = singleCodePoint(0x41);

  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = "Sans",
                                                        .locale = {},
                                                        .codePoints = points},
                                          candidates);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), NO_MATCH));
  CHECK(candidates.size() == 1);
}

TEST_CASE(
    "a repeated fallback query is answered from the cache with the same list")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto first = std::vector<FontFile>{};
  auto second = std::vector<FontFile>{};
  const auto points = singleCodePoint(0x627);
  const auto query = FallbackQuery{.primaryFamily = "Sans",
                                   .locale = "ar",
                                   .codePoints = points};

  REQUIRE(fonts.fallbackFonts(query, first).has_value());
  REQUIRE(fonts.fallbackFonts(query, second).has_value());

  REQUIRE(second.size() == first.size());
  CHECK(second.front().path == first.front().path);
  CHECK(second.back().faceIndex == first.back().faceIndex);
  CHECK(state.fallbackCalls == 1);
}

TEST_CASE("fallback queries with different code points do not share an entry")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto out = std::vector<FontFile>{};
  const auto hebrew = singleCodePoint(0x5D0);
  const auto arabic = singleCodePoint(0x627);

  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = "Sans",
                                           .locale = {},
                                           .codePoints = hebrew},
                             out)
              .has_value());
  REQUIRE(fonts
              .fallbackFonts(FallbackQuery{.primaryFamily = "Sans",
                                           .locale = {},
                                           .codePoints = arabic},
                             out)
              .has_value());

  CHECK(state.fallbackCalls == 2);
}

TEST_CASE("a query that was evicted from the cache is looked up again")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};

  for (auto index = 0U; index <= CACHE_SLOTS; ++index) {
    REQUIRE(fonts.findFont(queryOf("Family" + std::to_string(index)), file)
                .has_value());
  }
  REQUIRE(fonts.findFont(queryOf("Family0"), file).has_value());

  CHECK(state.findCalls == static_cast<int>(CACHE_SLOTS) + 2);
  CHECK(file.path == pathFor(queryOf("Family0")));
}

TEST_CASE("a family with an empty name is an invalid query for findFont")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};

  CHECK(isInvalidQuery(fonts.findFont(FontQuery{}, file)));
  CHECK(state.findCalls == 0);
  CHECK(state.opens == 0);
}

TEST_CASE("an out of range weight, stretch or slant is an invalid query")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};

  CHECK(isInvalidQuery(fonts.systemUiFont(FontQuery{.family = {},
                                                    .locale = {},
                                                    .weight = 0,
                                                    .slant = Slant::upright,
                                                    .stretch = REGULAR_STRETCH},
                                          file)));
  CHECK(isInvalidQuery(fonts.systemUiFont(FontQuery{.family = {},
                                                    .locale = {},
                                                    .weight = 1001,
                                                    .slant = Slant::upright,
                                                    .stretch = REGULAR_STRETCH},
                                          file)));
  CHECK(isInvalidQuery(fonts.systemUiFont(FontQuery{.family = {},
                                                    .locale = {},
                                                    .weight = REGULAR_WEIGHT,
                                                    .slant = Slant::upright,
                                                    .stretch = 49},
                                          file)));
  CHECK(isInvalidQuery(fonts.systemUiFont(FontQuery{.family = {},
                                                    .locale = {},
                                                    .weight = REGULAR_WEIGHT,
                                                    .slant = Slant::upright,
                                                    .stretch = 201},
                                          file)));
  CHECK(isInvalidQuery(
      fonts.systemUiFont(FontQuery{.family = {},
                                   .locale = {},
                                   .weight = REGULAR_WEIGHT,
                                   .slant =
                                       std::bit_cast<Slant>(std::uint8_t{7}),
                                   .stretch = REGULAR_STRETCH},
                         file)));
  CHECK(state.systemCalls == 0);
}

TEST_CASE("a family or locale that is not UTF-8 is an invalid query")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto file = FontFile{};
  const auto broken = std::string{"\xC3\x28", 2};

  CHECK(isInvalidQuery(fonts.findFont(FontQuery{.family = broken,
                                                .locale = {},
                                                .weight = REGULAR_WEIGHT,
                                                .slant = Slant::upright,
                                                .stretch = REGULAR_STRETCH},
                                      file)));
  CHECK(isInvalidQuery(fonts.systemUiFont(FontQuery{.family = {},
                                                    .locale = broken,
                                                    .weight = REGULAR_WEIGHT,
                                                    .slant = Slant::upright,
                                                    .stretch = REGULAR_STRETCH},
                                          file)));
  CHECK(state.findCalls == 0);
  CHECK(state.systemCalls == 0);
}

TEST_CASE(
    "an empty, surrogate or too large code point list is an invalid query")
{
  auto state = FakeState{};
  auto fonts = FontDiscovery{std::make_unique<FakeBackend>(state)};
  auto out = std::vector<FontFile>{};
  const auto none = std::vector<char32_t>{};
  const auto surrogate = singleCodePoint(0xD800);
  const auto beyond = singleCodePoint(0x110000);
  const auto many = std::vector<char32_t>(MAX_FALLBACK_CODE_POINTS + 1, 0x41);

  CHECK(isInvalidQuery(
      fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                        .locale = {},
                                        .codePoints = codePointsOf(none)},
                          out)));
  CHECK(isInvalidQuery(
      fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                        .locale = {},
                                        .codePoints = codePointsOf(surrogate)},
                          out)));
  CHECK(isInvalidQuery(
      fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                        .locale = {},
                                        .codePoints = codePointsOf(beyond)},
                          out)));
  CHECK(isInvalidQuery(
      fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                        .locale = {},
                                        .codePoints = codePointsOf(many)},
                          out)));
  CHECK(state.fallbackCalls == 0);
  CHECK(state.opens == 0);
}
