#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/json/writer.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace
{
namespace errors = nacar::json_errors;

bool rejectedWith(std::string_view text, const nacar::ErrorDefinition& code)
{
  const auto result = nacar::json::parse(text);
  return !result && nacar::is(result.error(), code);
}

std::string nested(std::size_t depth)
{
  return std::string(depth, '[') + std::string(depth, ']');
}
}

TEST_CASE("parse accepts each scalar as the top-level value")
{
  CHECK(nacar::json::parse("null").has_value());
  CHECK(nacar::json::parse("true").has_value());
  CHECK(nacar::json::parse("false").has_value());
  CHECK(nacar::json::parse("0").has_value());
  CHECK(nacar::json::parse("\"text\"").has_value());
}

TEST_CASE("parse accepts whitespace of space, tab, newline and carriage return")
{
  CHECK(nacar::json::parse(" \t\r\n[ 1 ,\r\n2 ]\t\n").has_value());
}

TEST_CASE("parse rejects empty text and whitespace only text")
{
  CHECK(rejectedWith("", errors::INVALID_JSON));
  CHECK(rejectedWith(" \n", errors::INVALID_JSON));
}

TEST_CASE("parse rejects comments in both forms")
{
  CHECK(rejectedWith("[1] // trailing", errors::INVALID_JSON));
  CHECK(rejectedWith("/* leading */ 1", errors::INVALID_JSON));
}

TEST_CASE("parse rejects trailing commas in arrays and objects")
{
  CHECK(rejectedWith("[1,]", errors::INVALID_JSON));
  CHECK(rejectedWith("{\"a\":1,}", errors::INVALID_JSON));
}

TEST_CASE("parse rejects NaN and infinity literals")
{
  CHECK(rejectedWith("NaN", errors::INVALID_JSON));
  CHECK(rejectedWith("Infinity", errors::INVALID_JSON));
  CHECK(rejectedWith("-Infinity", errors::INVALID_JSON));
}

TEST_CASE("parse rejects numbers that break the RFC 8259 grammar")
{
  CHECK(rejectedWith("01", errors::INVALID_JSON));
  CHECK(rejectedWith("+1", errors::INVALID_JSON));
  CHECK(rejectedWith(".5", errors::INVALID_JSON));
  CHECK(rejectedWith("1.", errors::INVALID_JSON));
  CHECK(rejectedWith("1e", errors::INVALID_JSON));
  CHECK(rejectedWith("0x10", errors::INVALID_JSON));
}

TEST_CASE("parse rejects single quotes, unquoted keys and missing commas")
{
  CHECK(rejectedWith("'a'", errors::INVALID_JSON));
  CHECK(rejectedWith("{a:1}", errors::INVALID_JSON));
  CHECK(rejectedWith("[1 2]", errors::INVALID_JSON));
}

TEST_CASE("parse rejects truncated literals and unterminated structures")
{
  CHECK(rejectedWith("tru", errors::INVALID_JSON));
  CHECK(rejectedWith("nul", errors::INVALID_JSON));
  CHECK(rejectedWith("\"abc", errors::INVALID_JSON));
  CHECK(rejectedWith("[1", errors::INVALID_JSON));
  CHECK(rejectedWith("{\"a\"", errors::INVALID_JSON));
}

TEST_CASE("parse rejects unescaped control characters in strings")
{
  CHECK(rejectedWith("\"a\x01z\"", errors::INVALID_JSON));
  CHECK(rejectedWith("\"line\nbreak\"", errors::INVALID_JSON));
}

TEST_CASE("parse rejects invalid escape sequences")
{
  CHECK(rejectedWith("\"\\x41\"", errors::INVALID_JSON));
  CHECK(rejectedWith("\"\\u00G1\"", errors::INVALID_JSON));
}

TEST_CASE("parse rejects lone surrogate escapes")
{
  CHECK(rejectedWith("\"\\uD800\"", errors::INVALID_JSON));
  CHECK(rejectedWith("\"\\uDC00\"", errors::INVALID_JSON));
  CHECK(rejectedWith("\"\\uD800\\u0041\"", errors::INVALID_JSON));
}

TEST_CASE("parse accepts a surrogate pair escape")
{
  CHECK(nacar::json::parse("\"\\uD834\\uDD1E\"").has_value());
}

TEST_CASE("parse rejects a byte order mark")
{
  CHECK(rejectedWith("\xEF\xBB\xBF{}", errors::INVALID_JSON));
}

TEST_CASE("parse rejects text that is not valid UTF-8")
{
  CHECK(rejectedWith("\"\xFF\"", errors::INVALID_UTF8));
  CHECK(rejectedWith("\"\xC0\xAF\"", errors::INVALID_UTF8));
  CHECK(rejectedWith("\"\xED\xA0\x80\"", errors::INVALID_UTF8));
  CHECK(rejectedWith("[1]\xFF", errors::INVALID_UTF8));
}

TEST_CASE("parse accepts text that is valid UTF-8 inside strings")
{
  CHECK(nacar::json::parse("\"\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\"")
            .has_value());
}

TEST_CASE("parse reports the byte position of a syntax error")
{
  const auto result = nacar::json::parse("[1,]");
  REQUIRE(!(result.has_value()));
  CHECK(nacar::is(result.error(), errors::INVALID_JSON));
  CHECK(result.error().detail.find(" at byte ") != std::string::npos);
}

TEST_CASE("parse accepts nesting up to the maximum depth")
{
  CHECK(nacar::json::parse(nested(nacar::json::MAX_DEPTH)).has_value());
}

TEST_CASE("parse rejects nesting one level deeper than the maximum depth")
{
  CHECK(rejectedWith(nested(nacar::json::MAX_DEPTH + 1), errors::TOO_DEEP));
  CHECK(rejectedWith("[{\"a\":" + nested(nacar::json::MAX_DEPTH) + "}]",
                     errors::TOO_DEEP));
}

TEST_CASE("parse accepts text of exactly the maximum size")
{
  const auto text = std::string(nacar::json::MAX_INPUT_BYTES - 1, ' ') + "1";
  REQUIRE(text.size() == nacar::json::MAX_INPUT_BYTES);
  CHECK(nacar::json::parse(text).has_value());
}

TEST_CASE("parse rejects text one byte larger than the maximum size")
{
  const auto text = std::string(nacar::json::MAX_INPUT_BYTES - 1, ' ') + "12";
  REQUIRE(text.size() == nacar::json::MAX_INPUT_BYTES + 1);
  CHECK(rejectedWith(text, errors::TOO_LARGE));
}

TEST_CASE("a parsed document can be move assigned over another document")
{
  auto target = nacar::json::parse("1");
  auto source = nacar::json::parse("[2]");
  REQUIRE(target.has_value());
  REQUIRE(source.has_value());
  *target = std::move(*source);

  auto writer = nacar::json::Writer{};
  writer.value(target->root());
  const auto written = writer.finish();
  REQUIRE(written.has_value());
  CHECK(*written == "[2]");
}
