#include "scratch-directory.hxx"
#include "text/fonts/font-drawable.hxx"
#include "textFileFaceFonts.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <freetype/freetype.h>
#include <freetype/fttypes.h>
#include <iterator>
#include <string>
#include <vector>

namespace
{
using nacar::test_support::ScratchDirectory;
using nacar::test_support::writeFile;
using nacar::text::fonts::FaceDrawability;

inline constexpr auto CODE_POINT_LIMIT = char32_t{0x110000};

std::string testFontText()
{
  for (const auto& file : nacar::test::textFileFaceFonts()) {
    if (file.name == "nacar-test-sans.ttf") {
      auto text = std::string{};
      text.reserve(file.bytes.size());
      for (const auto byte : file.bytes) {
        text.push_back(static_cast<char>(byte));
      }
      return text;
    }
  }
  return {};
}

std::vector<bool> freeTypeCoverage(const std::filesystem::path& file)
{
  auto library = FT_Library{nullptr};
  REQUIRE(FT_Init_FreeType(&library) == 0);
  auto face = FT_Face{nullptr};
  REQUIRE(FT_New_Face(library, file.string().c_str(), 0, &face) == 0);
  REQUIRE(FT_Select_Charmap(face, FT_ENCODING_UNICODE) == 0);
  auto mapped = std::vector<bool>(CODE_POINT_LIMIT, false);
  for (auto point = FT_ULong{0}; point < CODE_POINT_LIMIT; ++point) {
    mapped[point] = FT_Get_Char_Index(face, point) != 0;
  }
  FT_Done_Face(face);
  FT_Done_FreeType(library);
  return mapped;
}

std::vector<char32_t> boundarySamples(const std::vector<bool>& coverage)
{
  constexpr auto STRIDE = std::size_t{4096};
  auto samples = std::vector<char32_t>{};
  for (auto point = std::size_t{0}; point < coverage.size(); ++point) {
    const auto changed = point == 0 || coverage[point] != coverage[point - 1];
    if (changed || point % STRIDE == 0) {
      samples.push_back(static_cast<char32_t>(point));
    }
    if (changed && point > 0) {
      samples.push_back(static_cast<char32_t>(point - 1));
    }
  }
  return samples;
}

char32_t firstCoveredPoint(const std::vector<bool>& coverage)
{
  const auto found = std::ranges::find(coverage, true);
  REQUIRE(found != coverage.end());
  return static_cast<char32_t>(std::distance(coverage.begin(), found));
}
}

TEST_CASE("a face covers exactly the code points its Unicode charmap maps")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "sans.ttf";
  writeFile(file, testFontText());
  const auto expected = freeTypeCoverage(file);
  auto drawability = FaceDrawability{};
  auto errors = std::size_t{0};
  for (const auto point : boundarySamples(expected)) {
    const auto has = drawability.covers(file.string(), 0, point);
    if (!has || *has != expected[point]) {
      ++errors;
    }
  }
  const auto covered = std::ranges::count(expected, true);
  CHECK(errors == 0);
  CHECK(covered > 0);
  CHECK(covered < static_cast<std::ptrdiff_t>(CODE_POINT_LIMIT));
}

TEST_CASE("a face past the last face of its file covers no code point")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "sans.ttf";
  writeFile(file, testFontText());
  const auto expected = freeTypeCoverage(file);
  auto drawability = FaceDrawability{};
  const auto past =
      drawability.covers(file.string(), 1, firstCoveredPoint(expected));
  REQUIRE(past.has_value());
  CHECK_FALSE(*past);
}

TEST_CASE("a file that cannot be opened covers no code point")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "missing.ttf";
  auto drawability = FaceDrawability{};
  const auto has = drawability.covers(file.string(), 0, U'A');
  REQUIRE(has.has_value());
  CHECK_FALSE(*has);
}

TEST_CASE("a face keeps the coverage it was first read with after its file "
          "is removed")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "sans.ttf";
  writeFile(file, testFontText());
  const auto first = firstCoveredPoint(freeTypeCoverage(file));
  auto drawability = FaceDrawability{};
  const auto before = drawability.covers(file.string(), 0, first);
  REQUIRE(before.has_value());
  CHECK(*before);
  std::filesystem::remove(file);
  REQUIRE_FALSE(std::filesystem::exists(file));
  const auto after = drawability.covers(file.string(), 0, first);
  REQUIRE(after.has_value());
  CHECK(*after);
}
