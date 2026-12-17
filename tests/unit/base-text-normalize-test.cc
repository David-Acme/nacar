#include "base/text/map-text.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/text/normalize.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <string>
#include <string_view>
#include <utf8proc.h>

using Catch::Generators::from_range;

namespace
{
constexpr std::array<std::string_view, 6> ILL_FORMED{
    "\x80", "\xC0\x80", "\xED\xA0\x80", "\xE2\x82", "\xF4\x90\x80\x80", "\xFF",
};

constexpr std::array<std::string_view, 7> NORMALIZATION_SAMPLES{
    "e\xCC\x81",         "\xC3\xA9",     "\xE1\x84\x80\xE1\x85\xA1",
    "a\xCC\xA3\xCC\x82", "\xEF\xAC\x81", "plain text",
    "\xF0\x9F\x98\x80",
};

std::string normalized(std::string_view text)
{
  const auto result = nacar::normalizeNfc(text);
  REQUIRE(result.has_value());
  return *result;
}

std::string folded(std::string_view text)
{
  const auto result = nacar::foldCase(text);
  REQUIRE(result.has_value());
  return *result;
}
}

TEST_CASE("normalizeNfc composes a base letter and a combining acute accent")
{
  CHECK(normalized("e\xCC\x81") == "\xC3\xA9");
}

TEST_CASE("normalizeNfc keeps text that is already composed")
{
  CHECK(normalized("\xC3\xA9") == "\xC3\xA9");
}

TEST_CASE("normalizeNfc composes conjoining Hangul jamo into one syllable")
{
  CHECK(normalized("\xE1\x84\x80\xE1\x85\xA1") == "\xEA\xB0\x80");
}

TEST_CASE("normalizeNfc keeps a composed Hangul syllable")
{
  CHECK(normalized("\xEA\xB0\x80") == "\xEA\xB0\x80");
}

TEST_CASE("normalizeNfc orders combining marks by canonical combining class")
{
  CHECK(normalized("a\xCC\xA3\xCC\x82") == "\xE1\xBA\xAD");
  CHECK(normalized("a\xCC\x82\xCC\xA3") == "\xE1\xBA\xAD");
}

TEST_CASE("normalizeNfc keeps compatibility ligatures because it is not NFKC")
{
  CHECK(normalized("\xEF\xAC\x81") == "\xEF\xAC\x81");
}

TEST_CASE("normalizeNfc returns the empty text for the empty text")
{
  CHECK(normalized(std::string_view{}).empty());
}

TEST_CASE("normalizeNfc keeps embedded NUL bytes")
{
  const auto text = std::string_view{"a\0b", 3};

  CHECK(normalized(text) == text);
}

TEST_CASE("normalizeNfc is idempotent")
{
  const auto sample = GENERATE(from_range(NORMALIZATION_SAMPLES));
  const auto once = normalized(sample);

  CHECK(normalized(once) == once);
}

TEST_CASE("normalizeNfc rejects ill-formed UTF-8 with the invalid UTF-8 error")
{
  const auto sample = GENERATE(from_range(ILL_FORMED));

  const auto result = nacar::normalizeNfc(sample);

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::text_errors::INVALID_UTF8));
}

TEST_CASE(
    "the text error catalog pins the invalid UTF-8 and normalization codes")
{
  CHECK(nacar::text_errors::INVALID_UTF8.code == "text.invalid-utf8");
  CHECK(nacar::text_errors::NORMALIZATION_FAILED.code ==
        "text.normalization-failed");
}

TEST_CASE("foldCase folds the German sharp s to ss")
{
  CHECK(folded("Stra\xC3\x9F"
               "e") == "strasse");
  CHECK(folded("Stra\xC3\x9F"
               "e") == folded("STRASSE"));
}

TEST_CASE("foldCase maps final and capital sigma to the same letter")
{
  CHECK(folded("\xCF\x82") == "\xCF\x83");
  CHECK(folded("\xCE\xA3") == "\xCF\x83");
  CHECK(folded("\xCF\x83") == "\xCF\x83");
}

TEST_CASE("foldCase composes before it folds")
{
  CHECK(folded("E\xCC\x81") == "\xC3\xA9");
  CHECK(folded("E\xCC\x81") == folded("\xC3\x89"));
}

TEST_CASE("foldCase keeps compatibility characters because it is not NFKC")
{
  CHECK(folded("\xC2\xB2") == "\xC2\xB2");
  CHECK(folded("\xEF\xBC\xA1") == "\xEF\xBD\x81");
}

TEST_CASE("foldCase returns the empty text for the empty text")
{
  CHECK(folded(std::string_view{}).empty());
}

TEST_CASE("foldCase is idempotent")
{
  const auto sample = GENERATE(from_range(NORMALIZATION_SAMPLES));
  const auto once = folded(sample);

  CHECK(folded(once) == once);
}

TEST_CASE("foldCase rejects ill-formed UTF-8 with the invalid UTF-8 error")
{
  const auto sample = GENERATE(from_range(ILL_FORMED));

  const auto result = nacar::foldCase(sample);

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::text_errors::INVALID_UTF8));
}

TEST_CASE("mapText reports an out-of-memory result as normalization failure")
{
  const auto result = nacar::text_detail::mapText(
      nacar::text_detail::MapTextSpec{.text = "abc",
                                      .options = 0U,
                                      .map =
                                          [](const utf8proc_uint8_t*,
                                             utf8proc_ssize_t,
                                             utf8proc_uint8_t**,
                                             unsigned int) -> utf8proc_ssize_t {
                                        return UTF8PROC_ERROR_NOMEM;
                                      }});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::text_errors::NORMALIZATION_FAILED));
}

TEST_CASE("mapText reports an overflow result as normalization failure")
{
  const auto result = nacar::text_detail::mapText(
      nacar::text_detail::MapTextSpec{.text = "abc",
                                      .options = 0U,
                                      .map =
                                          [](const utf8proc_uint8_t*,
                                             utf8proc_ssize_t,
                                             utf8proc_uint8_t**,
                                             unsigned int) -> utf8proc_ssize_t {
                                        return UTF8PROC_ERROR_OVERFLOW;
                                      }});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::text_errors::NORMALIZATION_FAILED));
}

TEST_CASE("mapText reports a zero length without an output buffer as "
          "normalization failure")
{
  const auto result = nacar::text_detail::mapText(
      nacar::text_detail::MapTextSpec{.text = "abc",
                                      .options = 0U,
                                      .map = [](const utf8proc_uint8_t*,
                                                utf8proc_ssize_t,
                                                utf8proc_uint8_t**,
                                                unsigned int)
                                          -> utf8proc_ssize_t { return 0; }});

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::text_errors::NORMALIZATION_FAILED));
}

TEST_CASE("mapText passes the text and the options to utf8proc unchanged")
{
  const auto result = nacar::text_detail::mapText(
      nacar::text_detail::MapTextSpec{.text = "abc",
                                      .options = 12345U,
                                      .map = [](const utf8proc_uint8_t* data,
                                                utf8proc_ssize_t size,
                                                utf8proc_uint8_t** out,
                                                unsigned int options)
                                          -> utf8proc_ssize_t {
                                        if (size != 3 || options != 12345U ||
                                            data[0] != 'a' || data[2] != 'c') {
                                          return UTF8PROC_ERROR_INVALIDOPTS;
                                        }
                                        return utf8proc_map(data, size, out,
                                                            0U);
                                      }});

  REQUIRE(result.has_value());
  CHECK(*result == "abc");
}

TEST_CASE("mapText keeps every byte of the utf8proc result including NUL")
{
  const auto result = nacar::text_detail::mapText(
      nacar::text_detail::MapTextSpec{.text = std::string_view{"a\0b", 3},
                                      .options = 0U,
                                      .map = utf8proc_map});

  REQUIRE(result.has_value());
  CHECK(*result == std::string_view{"a\0b", 3});
}

TEST_CASE("mapText returns the empty text when utf8proc maps no bytes")
{
  const auto result = nacar::text_detail::mapText(
      nacar::text_detail::MapTextSpec{.text = "",
                                      .options = 0U,
                                      .map = utf8proc_map});

  REQUIRE(result.has_value());
  CHECK(result->empty());
}
