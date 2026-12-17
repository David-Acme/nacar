#include "fontconfigRealFonts.hxx"
#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
using nacar::is;
using nacar::text::fonts::FallbackQuery;
using nacar::text::fonts::FontDiscovery;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::openPlatformBackend;
using nacar::text_errors::NO_MATCH;

inline constexpr std::string_view FONT_NAME = "nacar-test-sans.ttf";
inline constexpr std::string_view CONFIG_NAME = "fonts.conf";
inline constexpr char32_t COVERED_POINT = U'A';
inline constexpr char32_t UNCOVERED_POINT = U'\u4E00';

std::filesystem::path rootDirectory()
{
  return std::filesystem::path{NACAR_FONTCONFIG_REAL_DIR};
}

std::filesystem::path fontDirectory()
{
  return rootDirectory() / "fonts";
}

std::filesystem::path cacheDirectory()
{
  return rootDirectory() / "cache";
}

std::filesystem::path configFile()
{
  return rootDirectory() / CONFIG_NAME;
}

std::filesystem::path fontFile()
{
  return fontDirectory() / FONT_NAME;
}

void writeFixtureFile(const std::filesystem::path& file,
                      std::string_view contents)
{
  auto stream = std::ofstream{file, std::ios::binary | std::ios::trunc};
  stream.write(contents.data(), static_cast<std::streamsize>(contents.size()));
  stream.close();
  REQUIRE(!stream.fail());
}

std::string configText()
{
  return std::string{
             "<?xml version=\"1.0\"?>\n"
             "<!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\">\n"
             "<fontconfig>\n  <dir>"} +
         fontDirectory().string() + "</dir>\n  <cachedir>" +
         cacheDirectory().string() + "</cachedir>\n</fontconfig>\n";
}

void installFixture()
{
  auto error = std::error_code{};
  std::filesystem::remove_all(rootDirectory(), error);
  std::filesystem::create_directories(fontDirectory(), error);
  std::filesystem::create_directories(cacheDirectory(), error);
  REQUIRE(!error);
  for (const auto& file : nacar::test::fontconfigRealFonts()) {
    if (file.name == FONT_NAME) {
      auto contents = std::string{};
      contents.reserve(file.bytes.size());
      for (const auto byte : file.bytes) {
        contents.push_back(static_cast<char>(byte));
      }
      writeFixtureFile(fontFile(), contents);
    }
  }
  writeFixtureFile(configFile(), configText());
}

void requireCtestEnvironment()
{
  const auto* value = std::getenv("FONTCONFIG_FILE");
  INFO(
      "run this test through ctest, which sets FONTCONFIG_FILE to the fixture");
  REQUIRE(value != nullptr);
  REQUIRE(std::string_view{value} == configFile().string());
}
}

TEST_CASE("the real fontconfig reports no match for a code point the only "
          "installed font lacks")
{
  installFixture();
  requireCtestEnvironment();
  auto fonts = FontDiscovery{openPlatformBackend()};
  const auto points = std::vector<char32_t>{UNCOVERED_POINT};
  auto candidates = std::vector<FontFile>{};

  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                                        .locale = {},
                                                        .codePoints = points},
                                          candidates);

  REQUIRE(!result.has_value());
  CHECK(is(result.error(), NO_MATCH));
  CHECK(candidates.empty());
}

TEST_CASE("the real fontconfig returns the only installed font for a code "
          "point it covers")
{
  installFixture();
  requireCtestEnvironment();
  auto fonts = FontDiscovery{openPlatformBackend()};
  const auto points = std::vector<char32_t>{COVERED_POINT};
  auto candidates = std::vector<FontFile>{};

  const auto result = fonts.fallbackFonts(FallbackQuery{.primaryFamily = {},
                                                        .locale = {},
                                                        .codePoints = points},
                                          candidates);

  REQUIRE(result.has_value());
  REQUIRE(candidates.size() == 1);
  auto error = std::error_code{};
  CHECK(std::filesystem::equivalent(candidates[0].path, fontFile(), error));
  CHECK(!error);
  CHECK(candidates[0].faceIndex == 0);
}
