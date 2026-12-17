#include "text/fonts/font-query.hxx"
#include "text/fonts/font-ranking.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <string>
#include <vector>

namespace
{
using nacar::text::fonts::bestFace;
using nacar::text::fonts::FaceWish;
using nacar::text::fonts::fallbackOrder;
using nacar::text::fonts::FallbackOrderSpec;
using nacar::text::fonts::familyKeyOfName;
using nacar::text::fonts::familyKeyOfPath;
using nacar::text::fonts::FontAxisValue;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::fontFileOf;
using nacar::text::fonts::languageOf;
using nacar::text::fonts::MAX_FONT_AXES;
using nacar::text::fonts::NO_FACE;
using nacar::text::fonts::REGULAR_WEIGHT;
using nacar::text::fonts::setAxes;
using nacar::text::fonts::SystemFace;
inline constexpr std::uint32_t WGHT_TAG = 0x77676874;
inline constexpr std::uint32_t SLNT_TAG = 0x736C6E74;
}

TEST_CASE("a family key is the file name prefix before the first separator")
{
  CHECK(familyKeyOfPath("/system/fonts/Roboto-Regular.ttf") == "roboto");
  CHECK(familyKeyOfPath("/system/fonts/NotoSansCJK-Regular.ttc") ==
        "notosanscjk");
  CHECK(familyKeyOfPath("/system/fonts/DroidSansFallback.ttf") ==
        "droidsansfallback");
  CHECK(familyKeyOfPath("/a/b/Cutive_Mono.ttf") == "cutive");
  CHECK(familyKeyOfPath("NoSeparator") == "noseparator");
}

TEST_CASE("a family name key ignores case and spaces")
{
  CHECK(familyKeyOfName("Noto Sans CJK") == "notosanscjk");
  CHECK(familyKeyOfName("ROBOTO") == "roboto");
  CHECK(familyKeyOfName("   ").empty());
}

TEST_CASE("a language is the locale subtag before the first separator")
{
  CHECK(languageOf("ja-JP") == "ja");
  CHECK(languageOf("en_US") == "en");
  CHECK(languageOf("und-Zsye") == "und");
  CHECK(languageOf("fr") == "fr");
  CHECK(languageOf("").empty());
}

TEST_CASE("no face is chosen from an empty list")
{
  const auto faces = std::vector<SystemFace>{};
  CHECK(bestFace(faces, FaceWish{}) == NO_FACE);
}

TEST_CASE("a family filter that names no listed family chooses no face")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/Roboto-Regular.ttf",
                 .family = "roboto",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{.family = "notosans",
                                 .locale = {},
                                 .weight = REGULAR_WEIGHT,
                                 .italic = false}) == NO_FACE);
}

TEST_CASE("a family filter keeps only faces of that family")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/Noto-Regular.ttf",
                 .family = "noto",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/Roboto-Regular.ttf",
                 .family = "roboto",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{.family = "roboto",
                                 .locale = {},
                                 .weight = REGULAR_WEIGHT,
                                 .italic = false}) == 1);
}

TEST_CASE("the face with the closest weight wins when style matches")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/a.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = 400,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/b.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = 700,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/c.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = 900,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = {},
                                 .weight = 700,
                                 .italic = false}) == 1);
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = {},
                                 .weight = 850,
                                 .italic = false}) == 2);
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = {},
                                 .weight = 100,
                                 .italic = false}) == 0);
}

TEST_CASE("a face whose italic flag matches is preferred over closer weight")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/upright.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = 400,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/italic.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = 700,
                 .italic = true,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = {},
                                 .weight = 400,
                                 .italic = true}) == 1);
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = {},
                                 .weight = 700,
                                 .italic = false}) == 0);
}

TEST_CASE("a language match is preferred over a closer weight")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/en.ttf",
                 .family = "a",
                 .locale = "en-Latn",
                 .weight = 400,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/ja.ttf",
                 .family = "a",
                 .locale = "ja-Jpan",
                 .weight = 700,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = "ja-JP",
                                 .weight = 400,
                                 .italic = false}) == 1);
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = "en-US",
                                 .weight = 700,
                                 .italic = false}) == 0);
}

TEST_CASE("a script subtag in the wanted locale matches the script of a face")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/latin.ttf",
                 .family = "a",
                 .locale = "en-Latn",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/emoji.ttf",
                 .family = "a",
                 .locale = "und-Zsye",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = "und-Zsye",
                                 .weight = REGULAR_WEIGHT,
                                 .italic = false}) == 1);
  CHECK(bestFace(faces, FaceWish{.family = {},
                                 .locale = "zh-Hans",
                                 .weight = REGULAR_WEIGHT,
                                 .italic = false}) == 0);
}

TEST_CASE("an empty wanted locale gives no language preference")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/en.ttf",
                 .family = "a",
                 .locale = "en-Latn",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/ja.ttf",
                 .family = "a",
                 .locale = "ja-Jpan",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{}) == 0);
}

TEST_CASE("equally good faces keep the first listed one")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/one.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/two.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(bestFace(faces, FaceWish{}) == 0);
}

TEST_CASE(
    "fallback order without a primary family or locale keeps the list order")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/a.ttf",
                 .family = "a",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/b.ttf",
                 .family = "b",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/c.ttf",
                 .family = "c",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(fallbackOrder(FallbackOrderSpec{.faces = faces,
                                        .primaryFamily = "",
                                        .locale = ""}) ==
        std::vector<std::size_t>{0, 1, 2});
}

TEST_CASE("fallback order lists the primary family first, then the locale")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/a.ttf",
                 .family = "a",
                 .locale = "ja-Jpan",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/roboto.ttf",
                 .family = "roboto",
                 .locale = {},
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/roboto-ja.ttf",
                 .family = "roboto",
                 .locale = "ja-Jpan",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(fallbackOrder(FallbackOrderSpec{.faces = faces,
                                        .primaryFamily = "Roboto",
                                        .locale = "ja-JP"}) ==
        std::vector<std::size_t>{2, 1, 0});
}

TEST_CASE("fallback order without a primary family still ranks by locale")
{
  const auto faces = std::vector<SystemFace>{
      SystemFace{.path = "/f/en.ttf",
                 .family = "a",
                 .locale = "en-Latn",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/ja1.ttf",
                 .family = "b",
                 .locale = "ja-Jpan",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
      SystemFace{.path = "/f/ja2.ttf",
                 .family = "c",
                 .locale = "ja-Jpan",
                 .weight = REGULAR_WEIGHT,
                 .italic = false,
                 .faceIndex = 0},
  };
  CHECK(fallbackOrder(FallbackOrderSpec{.faces = faces,
                                        .primaryFamily = "",
                                        .locale = "ja"}) ==
        std::vector<std::size_t>{1, 2, 0});
}

TEST_CASE("fallback order of no faces is empty")
{
  CHECK(fallbackOrder(FallbackOrderSpec{.faces = {},
                                        .primaryFamily = "Roboto",
                                        .locale = "ja"})
            .empty());
}

TEST_CASE("the axis values of a face keep the order the platform lists them")
{
  const auto listed =
      std::vector<FontAxisValue>{FontAxisValue{.tag = WGHT_TAG,
                                               .value = 700.0F},
                                 FontAxisValue{.tag = SLNT_TAG,
                                               .value = -12.0F}};
  auto face = SystemFace{};
  setAxes(face, listed.size(),
          [&listed](std::size_t index) { return listed[index]; });
  const auto axes = std::span{face.axes};
  CHECK(face.axisCount == 2);
  CHECK(axes[0].tag == WGHT_TAG);
  CHECK(axes[0].value == 700.0F);
  CHECK(axes[1].tag == SLNT_TAG);
  CHECK(axes[1].value == -12.0F);
}

TEST_CASE(
    "a face with more axes than the catalog holds reads only the catalog size")
{
  auto reads = std::size_t{0};
  auto face = SystemFace{};
  setAxes(face, MAX_FONT_AXES + 1, [&reads](std::size_t index) {
    ++reads;
    return FontAxisValue{.tag = static_cast<std::uint32_t>(index),
                         .value = 0.0F};
  });
  const auto axes = std::span{face.axes};
  CHECK(face.axisCount == MAX_FONT_AXES + 1);
  CHECK(reads == MAX_FONT_AXES);
  CHECK(axes[MAX_FONT_AXES - 1].tag == MAX_FONT_AXES - 1);
}

TEST_CASE("a face with up to 16 axes becomes a font file with its path, face "
          "index and axes")
{
  auto face = SystemFace{};
  face.path = "/system/fonts/NacarTestVariable.ttf";
  face.faceIndex = 2;
  setAxes(face, MAX_FONT_AXES, [](std::size_t index) {
    return FontAxisValue{.tag = WGHT_TAG, .value = static_cast<float>(index)};
  });
  auto file = FontFile{};
  const auto result = fontFileOf(face, file);
  REQUIRE(result.has_value());
  CHECK(file.path == "/system/fonts/NacarTestVariable.ttf");
  CHECK(file.faceIndex == 2);
  CHECK(file.axisCount == MAX_FONT_AXES);
  CHECK(std::span{file.axes}[MAX_FONT_AXES - 1].value == 15.0F);
}

TEST_CASE("a face with more than 16 axes is not a font file")
{
  auto face = SystemFace{};
  setAxes(face, MAX_FONT_AXES + 1, [](std::size_t) { return FontAxisValue{}; });
  auto file = FontFile{};
  const auto result = fontFileOf(face, file);
  CHECK(!result);
  CHECK(is(result.error(), nacar::text_errors::TOO_MANY_AXES));
}
