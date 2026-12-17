#include "text/font-face.hxx"
#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#ifdef NACAR_FONT_CORE_TEXT
#include <chrono>
#endif
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <freetype/freetype.h>
#include <freetype/fttypes.h>
#include <fstream>
#include <ios>
#include <map>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::is;
using nacar::Result;
using nacar::text::FontFace;
using nacar::text::fonts::FallbackQuery;
using nacar::text::fonts::FontDiscovery;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::FontQuery;
using nacar::text::fonts::openPlatformBackend;
using nacar::text::fonts::REGULAR_STRETCH;
using nacar::text::fonts::REGULAR_WEIGHT;
using nacar::text::fonts::Slant;
using nacar::text_errors::NO_MATCH;

struct Script
{
  char32_t codePoint;
  const char* key;
  const char* name;
  const char* locale;
};

inline constexpr auto SCRIPTS = std::array<Script, 4>{
    Script{.codePoint = 0x05D0,
           .key = "hebrew",
           .name = "Hebrew alef",
           .locale = "he-Hebr"},
    Script{.codePoint = 0x0627,
           .key = "arabic",
           .name = "Arabic alef",
           .locale = "ar-Arab"},
    Script{.codePoint = 0x4E00,
           .key = "cjk",
           .name = "CJK ideograph",
           .locale = "zh-Hans"},
    Script{.codePoint = 0x1F600,
           .key = "emoji",
           .name = "emoji grinning face",
           .locale = "und-Zsye"},
};

bool systemFontsRequired()
{
  const auto* value = std::getenv("NACAR_REQUIRE_SYSTEM_FONTS");
  return value != nullptr && std::string_view{value} == "1";
}

std::vector<std::string> fallbackExemptScripts()
{
  auto keys = std::vector<std::string>{};
  const auto* value = std::getenv("NACAR_FALLBACK_EXEMPT_SCRIPTS");
  if (!systemFontsRequired() || value == nullptr) {
    return keys;
  }
  auto rest = std::string_view{value};
  while (!rest.empty()) {
    const auto comma = rest.find(',');
    keys.emplace_back(rest.substr(0, comma));
    rest = comma == std::string_view::npos ? std::string_view{}
                                           : rest.substr(comma + 1);
  }
  return keys;
}

bool systemFontsAvailable(const Result<void>& result)
{
  if (result.has_value()) {
    return true;
  }
  REQUIRE(!systemFontsRequired());
  return false;
}

std::vector<std::byte> readFontFile(const std::string& path)
{
  auto stream = std::ifstream{path, std::ios::binary};
  auto bytes = std::vector<std::byte>{};
  auto chunk = std::array<char, 1U << 16U>{};
  while (
      stream.read(chunk.data(), static_cast<std::streamsize>(chunk.size())) ||
      stream.gcount() > 0) {
    const auto view = std::as_bytes(
        std::span{chunk.data(), static_cast<std::size_t>(stream.gcount())});
    bytes.insert(bytes.end(), view.begin(), view.end());
  }
  return bytes;
}

#ifdef NACAR_FONT_FACE_NAMES
using FontBytesByPath = std::map<std::string, std::vector<std::byte>>;

const std::vector<std::byte>& cachedFontFile(FontBytesByPath& cache,
                                             const std::string& path)
{
  const auto found = cache.find(path);
  if (found != cache.end()) {
    return found->second;
  }
  return cache.emplace(path, readFontFile(path)).first->second;
}
#endif

std::string tagAt(std::span<const std::byte> bytes, std::size_t offset)
{
  auto tag = std::string{};
  for (auto index = offset; index < offset + 4 && index < bytes.size();
       ++index) {
    tag.push_back(static_cast<char>(bytes[index]));
  }
  return tag;
}

std::uint32_t bigEndianAt(std::span<const std::byte> bytes, std::size_t offset)
{
  auto value = std::uint32_t{0};
  for (auto index = offset; index < offset + 4 && index < bytes.size();
       ++index) {
    value = (value << 8U) | std::to_integer<std::uint32_t>(bytes[index]);
  }
  return value;
}

struct DescribeLoadSpec
{
  const std::string& path;
  std::span<const std::byte> bytes;
  const Result<FontFace>& face;
};

std::string describeLoad(DescribeLoadSpec spec)
{
  const auto [path, bytes, face] = spec;
  constexpr auto TABLE_COUNT_OFFSET = std::size_t{4};
  constexpr auto TABLE_DIRECTORY_OFFSET = std::size_t{12};
  constexpr auto TABLE_RECORD_BYTES = std::size_t{16};
  auto text = path + " bytes " + std::to_string(bytes.size()) + " magic " +
              tagAt(bytes, 0);
  auto font = std::size_t{0};
  if (tagAt(bytes, 0) == "ttcf") {
    font = bigEndianAt(bytes, TABLE_DIRECTORY_OFFSET);
  }
  const auto tables = bigEndianAt(bytes, font + TABLE_COUNT_OFFSET) >> 16U;
  text += " tables";
  for (auto table = std::size_t{0}; table < tables; ++table) {
    text += " " + tagAt(bytes, font + TABLE_DIRECTORY_OFFSET +
                                   table * TABLE_RECORD_BYTES);
  }
  if (!face && face.error().definition != nullptr) {
    text += " error " + std::string{face.error().definition->code};
  }
  return text;
}

std::string familyNameOf(const FontFace& face)
{
  const auto* name = face.freeTypeFace()->family_name;
  return name != nullptr ? std::string{name} : std::string{};
}

bool covers(const FontFace& face, char32_t codePoint)
{
  return FT_Get_Char_Index(face.freeTypeFace(),
                           static_cast<FT_ULong>(codePoint)) != 0;
}
}

TEST_CASE("the system UI font is a file that the font loader accepts")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto file = FontFile{};

  const auto found = fonts.systemUiFont(FontQuery{}, file);
  if (!systemFontsAvailable(found)) {
    SKIP("this platform has no system UI font through its backend");
  }

  REQUIRE(std::filesystem::exists(file.path));
  const auto bytes = readFontFile(file.path);
  const auto face = FontFace::load(bytes, file);
  INFO(describeLoad(
      DescribeLoadSpec{.path = file.path, .bytes = bytes, .face = face}));
  CHECK(face.has_value());
}

TEST_CASE(
    "findFont returns a face whose family name is the name it was asked for")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto systemFile = FontFile{};
  const auto available = fonts.systemUiFont(FontQuery{}, systemFile);
  if (!systemFontsAvailable(available)) {
    SKIP("this platform has no system UI font through its backend");
  }
  const auto systemBytes = readFontFile(systemFile.path);
  const auto systemFace = FontFace::load(systemBytes, systemFile);
  INFO(describeLoad(DescribeLoadSpec{.path = systemFile.path,
                                     .bytes = systemBytes,
                                     .face = systemFace}));
  REQUIRE(systemFace.has_value());
  const auto family = familyNameOf(*systemFace);
  REQUIRE(!family.empty());

  auto found = FontFile{};
  REQUIRE(fonts
              .findFont(FontQuery{.family = family,
                                  .locale = {},
                                  .weight = REGULAR_WEIGHT,
                                  .slant = Slant::upright,
                                  .stretch = REGULAR_STRETCH},
                        found)
              .has_value());

  const auto bytes = readFontFile(found.path);
  const auto face = FontFace::load(bytes, found);
  REQUIRE(face.has_value());
  CHECK(familyNameOf(*face) == family);
}

TEST_CASE("findFont reports no match for a family that is not installed")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto probe = FontFile{};
  if (!systemFontsAvailable(fonts.systemUiFont(FontQuery{}, probe))) {
    SKIP("this platform has no system UI font through its backend");
  }

  auto file = FontFile{};
  const auto result =
      fonts.findFont(FontQuery{.family = "nacar no such family 4711",
                               .locale = {},
                               .weight = REGULAR_WEIGHT,
                               .slant = Slant::upright,
                               .stretch = REGULAR_STRETCH},
                     file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), NO_MATCH));
}

TEST_CASE("a fallback font covers Hebrew, Arabic, CJK and emoji code points")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto probe = FontFile{};
  if (!systemFontsAvailable(fonts.systemUiFont(FontQuery{}, probe))) {
    SKIP("this platform has no system UI font through its backend");
  }

  const auto exempt = fallbackExemptScripts();
  for (const auto& key : exempt) {
    CAPTURE(key);
    REQUIRE(std::ranges::any_of(SCRIPTS, [&key](const Script& script) {
      return key == script.key;
    }));
  }
  for (const auto& script : SCRIPTS) {
    CAPTURE(script.name, static_cast<std::uint32_t>(script.codePoint));
    const auto points = std::vector<char32_t>{script.codePoint};
    auto candidates = std::vector<FontFile>{};
    const auto result =
        fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                          .locale = script.locale,
                                          .codePoints = points},
                            candidates);
    if (!result.has_value() && is(result.error(), NO_MATCH)) {
      if (!systemFontsRequired()) {
        WARN("no installed font covers " << script.name << ", skipped");
        continue;
      }
      if (std::ranges::find(exempt, script.key) != exempt.end()) {
        WARN("not checked, exempt by NACAR_FALLBACK_EXEMPT_SCRIPTS: "
             << script.name);
        continue;
      }
      FAIL_CHECK("no installed font covers " << script.name);
      continue;
    }
    REQUIRE(result.has_value());

    auto covered = false;
    auto failedLoads = std::string{};
    for (const auto& candidate : candidates) {
      const auto bytes = readFontFile(candidate.path);
      const auto face = FontFace::load(bytes, candidate);
      if (!face.has_value()) {
        failedLoads += describeLoad(DescribeLoadSpec{.path = candidate.path,
                                                     .bytes = bytes,
                                                     .face = face}) +
                       "; ";
      }
      if (face.has_value() && covers(*face, script.codePoint)) {
        covered = true;
        break;
      }
    }
    INFO("failed loads: " << failedLoads);
    CHECK(covered);
  }
}

#ifdef NACAR_FONT_CORE_TEXT
TEST_CASE("findFont does not offer a private system family such as .SF NS")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto probe = FontFile{};
  if (!systemFontsAvailable(fonts.systemUiFont(FontQuery{}, probe))) {
    SKIP("this platform has no system UI font through its backend");
  }

  auto file = FontFile{};
  const auto result = fonts.findFont(FontQuery{.family = ".SF NS",
                                               .locale = {},
                                               .weight = REGULAR_WEIGHT,
                                               .slant = Slant::upright,
                                               .stretch = REGULAR_STRETCH},
                                     file);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), NO_MATCH));
}

TEST_CASE("findFont System Font resolves a drawable face and reports its time")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto file = FontFile{};
  const auto started = std::chrono::steady_clock::now();
  const auto result = fonts.findFont(FontQuery{.family = "System Font",
                                               .locale = {},
                                               .weight = REGULAR_WEIGHT,
                                               .slant = Slant::upright,
                                               .stretch = REGULAR_STRETCH},
                                     file);
  const auto elapsed = std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - started);
  WARN("findFont(\"System Font\") took " << elapsed.count() << " ms");
  REQUIRE(result.has_value());
  const auto bytes = readFontFile(file.path);
  CHECK(FontFace::load(bytes, file).has_value());
}
#endif

#ifdef NACAR_FONT_COVERAGE_LISTING
TEST_CASE("a fallback query over CJK, Hebrew and Arabic lists only faces that "
          "add coverage")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto probe = FontFile{};
  REQUIRE(fonts.systemUiFont(FontQuery{}, probe).has_value());
  auto points = std::vector<char32_t>{};
  for (auto point = char32_t{0x4E00}; point < 0x4E00 + 128; ++point) {
    points.push_back(point);
  }
  for (auto point = char32_t{0x05D0}; point <= 0x05EA; ++point) {
    points.push_back(point);
  }
  for (auto point = char32_t{0x0621}; point <= 0x064A; ++point) {
    points.push_back(point);
  }
  auto listed = std::vector<FontFile>{};
  const auto started = std::chrono::steady_clock::now();
  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                                        .locale = {},
                                                        .codePoints = points},
                                          listed);
  const auto elapsed = std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - started);
  WARN("fallbackFonts over " << points.size() << " code points took "
                             << elapsed.count() << " ms and listed "
                             << listed.size() << " faces");
  REQUIRE(result.has_value());
  CHECK(listed.size() <= nacar::text::fonts::MAX_FALLBACK_CANDIDATES);
  auto covered = std::vector<bool>(points.size(), false);
  for (const auto& candidate : listed) {
    CAPTURE(candidate.path, candidate.faceIndex);
    const auto bytes = readFontFile(candidate.path);
    const auto face = FontFace::load(bytes, candidate);
    REQUIRE(face.has_value());
    auto adds = false;
    for (auto point = std::size_t{0}; point < points.size(); ++point) {
      const auto has = covers(*face, points[point]);
      adds = adds || (has && !covered[point]);
      covered[point] = covered[point] || has;
    }
    CHECK(adds);
  }
}
#endif

#ifdef NACAR_FONT_FACE_NAMES
TEST_CASE(
    "each face of an installed collection is found by its own family name")
{
  auto fonts = FontDiscovery{openPlatformBackend()};
  auto fallback = std::vector<FontFile>{};
  const auto points = std::vector<char32_t>{0x4E00};
  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                                        .locale = "zh-Hans",
                                                        .codePoints = points},
                                          fallback);
  if (!systemFontsAvailable(result)) {
    SKIP("this platform has no system UI font through its backend");
  }
  auto files = FontBytesByPath{};
  const auto collection =
      std::ranges::find_if(fallback, [&files](const FontFile& candidate) {
        return tagAt(cachedFontFile(files, candidate.path), 0) == "ttcf";
      });
  if (collection == fallback.end()) {
    for (const auto& candidate : fallback) {
      UNSCOPED_INFO("fallback face "
                    << candidate.path << " #" << candidate.faceIndex
                    << " starts with '"
                    << tagAt(cachedFontFile(files, candidate.path), 0) << "'");
    }
    REQUIRE(!systemFontsRequired());
    SKIP("no installed font collection covers the CJK code point");
  }

  const auto& bytes = cachedFontFile(files, collection->path);
  const auto first = FontFace::load(bytes, FontFile{});
  INFO(describeLoad(DescribeLoadSpec{.path = collection->path,
                                     .bytes = bytes,
                                     .face = first}));
  REQUIRE(first.has_value());
  const auto faces =
      static_cast<std::uint32_t>(first->freeTypeFace()->num_faces);
  REQUIRE(faces > 1);

  for (auto index = 0U; index < faces; ++index) {
    auto indexed = FontFile{};
    indexed.faceIndex = index;
    const auto face = FontFace::load(bytes, indexed);
    REQUIRE(face.has_value());
    const auto family = familyNameOf(*face);
    if (family.empty()) {
      continue;
    }
    CAPTURE(index, family);
    auto found = FontFile{};
    const auto lookup = fonts.findFont(FontQuery{.family = family,
                                                 .locale = {},
                                                 .weight = REGULAR_WEIGHT,
                                                 .slant = Slant::upright,
                                                 .stretch = REGULAR_STRETCH},
                                       found);
#ifdef NACAR_FONT_CORE_TEXT
    if (family.starts_with('.')) {
      REQUIRE(!lookup.has_value());
      CHECK(is(lookup.error(), NO_MATCH));
      continue;
    }
#endif
    REQUIRE(lookup.has_value());
    const auto& foundBytes = cachedFontFile(files, found.path);
    const auto foundFace = FontFace::load(foundBytes, found);
    REQUIRE(foundFace.has_value());
    CHECK(familyNameOf(*foundFace) == family);
  }
}
#endif
