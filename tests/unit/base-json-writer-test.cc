#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/json/writer.hxx>
#include <string>
#include <string_view>

namespace
{
namespace errors = nacar::json_errors;

std::string writtenString(std::string_view text)
{
  auto writer = nacar::json::Writer{};
  writer.string(text);
  return writer.finish().value();
}

std::string writtenNumber(double value)
{
  auto writer = nacar::json::Writer{};
  writer.number(value);
  return writer.finish().value();
}

template <typename T>
bool failsWith(const nacar::Result<T>& result,
               const nacar::ErrorDefinition& code)
{
  return !result && nacar::is(result.error(), code);
}
}

TEST_CASE("writer produces compact output for nested containers")
{
  auto writer = nacar::json::Writer{};
  writer.beginObject();
  writer.key("name");
  writer.string("nacar");
  writer.key("items");
  writer.beginArray();
  writer.integer(1);
  writer.null();
  writer.boolean(true);
  writer.endArray();
  writer.key("empty");
  writer.beginObject();
  writer.endObject();
  writer.endObject();
  CHECK(writer.finish().value() ==
        R"({"name":"nacar","items":[1,null,true],"empty":{}})");
}

TEST_CASE("writer keeps members in the order they were written")
{
  auto writer = nacar::json::Writer{};
  writer.beginObject();
  writer.key("b");
  writer.integer(1);
  writer.key("a");
  writer.integer(2);
  writer.endObject();
  CHECK(writer.finish().value() == R"({"b":1,"a":2})");
}

TEST_CASE("writer writes a top-level scalar without separators")
{
  auto writer = nacar::json::Writer{};
  writer.boolean(false);
  CHECK(writer.finish().value() == "false");
}

TEST_CASE("writer escapes quotes, backslashes and short control escapes")
{
  CHECK(writtenString("\"\\\b\f\n\r\t/") == R"("\"\\\b\f\n\r\t/")");
}

TEST_CASE("writer escapes other control characters as code units")
{
  CHECK(writtenString(std::string_view{"\x01\x1f", 2}) == R"("\u0001\u001f")");
}

TEST_CASE("writer escapes the line and paragraph separators")
{
  CHECK(writtenString("\xE2\x80\xA8") == R"("\u2028")");
  CHECK(writtenString("\xE2\x80\xA9") == R"("\u2029")");
}

TEST_CASE("writer writes delete and other UTF-8 text unescaped")
{
  CHECK(writtenString("\x7F") == std::string{"\"\x7F\""});
  CHECK(writtenString("\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80") ==
        "\"\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\"");
}

TEST_CASE("writer writes integers at the int64 limits exactly")
{
  auto low = nacar::json::Writer{};
  low.integer(std::numeric_limits<std::int64_t>::min());
  CHECK(low.finish().value() == "-9223372036854775808");
  auto high = nacar::json::Writer{};
  high.integer(std::numeric_limits<std::int64_t>::max());
  CHECK(high.finish().value() == "9223372036854775807");
}

TEST_CASE("writer writes whole doubles with a fraction part")
{
  CHECK(writtenNumber(1.0) == "1.0");
  CHECK(writtenNumber(-0.0) == "-0.0");
  CHECK(writtenNumber(0.1) == "0.1");
}

TEST_CASE("writer writes large and small doubles in exponent form")
{
  CHECK(writtenNumber(1e20) == "1e+20");
  CHECK(writtenNumber(5e-324) == "5e-324");
  CHECK(writtenNumber(std::numeric_limits<double>::max()) ==
        "1.7976931348623157e+308");
}

TEST_CASE("writer writes the shortest text that reads back as the same double")
{
  CHECK(writtenNumber(0.1 + 0.2) == "0.30000000000000004");
}

TEST_CASE("writer rejects NaN and infinities")
{
  auto nan = nacar::json::Writer{};
  nan.number(std::numeric_limits<double>::quiet_NaN());
  CHECK(failsWith(nan.finish(), errors::NON_FINITE));

  auto positive = nacar::json::Writer{};
  positive.number(std::numeric_limits<double>::infinity());
  CHECK(failsWith(positive.finish(), errors::NON_FINITE));

  auto negative = nacar::json::Writer{};
  negative.number(-std::numeric_limits<double>::infinity());
  CHECK(failsWith(negative.finish(), errors::NON_FINITE));
}

TEST_CASE("writer rejects a string that is not valid UTF-8")
{
  auto writer = nacar::json::Writer{};
  writer.string("\xFF");
  CHECK(failsWith(writer.finish(), errors::INVALID_UTF8));
}

TEST_CASE("writer rejects a member name that is not valid UTF-8")
{
  auto writer = nacar::json::Writer{};
  writer.beginObject();
  writer.key("\xC0\xAF");
  writer.integer(1);
  writer.endObject();
  CHECK(failsWith(writer.finish(), errors::INVALID_UTF8));
}

TEST_CASE("writer rejects a key outside an object")
{
  auto writer = nacar::json::Writer{};
  writer.key("a");
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects a value inside an object without a key")
{
  auto writer = nacar::json::Writer{};
  writer.beginObject();
  writer.integer(1);
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects two keys in a row")
{
  auto writer = nacar::json::Writer{};
  writer.beginObject();
  writer.key("a");
  writer.key("b");
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects closing an object with a pending key")
{
  auto writer = nacar::json::Writer{};
  writer.beginObject();
  writer.key("a");
  writer.endObject();
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects closing the wrong kind of container")
{
  auto array = nacar::json::Writer{};
  array.beginObject();
  array.endArray();
  CHECK(failsWith(array.finish(), errors::INVALID_STATE));

  auto object = nacar::json::Writer{};
  object.beginArray();
  object.endObject();
  CHECK(failsWith(object.finish(), errors::INVALID_STATE));

  auto unopened = nacar::json::Writer{};
  unopened.endArray();
  CHECK(failsWith(unopened.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects finishing before any value was written")
{
  auto writer = nacar::json::Writer{};
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects finishing with an open container")
{
  auto writer = nacar::json::Writer{};
  writer.beginArray();
  writer.integer(1);
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer rejects a second top-level value")
{
  auto writer = nacar::json::Writer{};
  writer.integer(1);
  writer.integer(2);
  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer keeps the first error it sees")
{
  auto writer = nacar::json::Writer{};
  writer.number(std::numeric_limits<double>::quiet_NaN());
  writer.string("\xFF");
  writer.integer(1);
  CHECK(failsWith(writer.finish(), errors::NON_FINITE));
}

TEST_CASE("writer reject records a caller supplied error")
{
  auto writer = nacar::json::Writer{};
  writer.reject(nacar::Error{.definition = &errors::WRONG_KIND,
                             .detail = "from the caller",
                             .fields = {}});
  writer.integer(1);
  const auto result = writer.finish();
  REQUIRE(!(result.has_value()));
  CHECK(nacar::is(result.error(), errors::WRONG_KIND));
  CHECK(result.error().detail == "from the caller");
}

TEST_CASE("writer reject keeps the first of two caller supplied errors")
{
  auto writer = nacar::json::Writer{};
  writer.reject(nacar::Error{.definition = &errors::WRONG_KIND,
                             .detail = "first",
                             .fields = {}});
  writer.reject(nacar::Error{.definition = &errors::MISSING_FIELD,
                             .detail = "second",
                             .fields = {}});
  const auto result = writer.finish();
  REQUIRE(!(result.has_value()));
  CHECK(nacar::is(result.error(), errors::WRONG_KIND));
  CHECK(result.error().detail == "first");
}

TEST_CASE("writer copies a parsed value byte for byte in canonical form")
{
  const auto text = std::string{
      R"({"a":[1,2.5,"x ",null,true,{}],"n":-0,"big":9223372036854775808,"e":1E2})"};
  const auto document = nacar::json::parse(text);
  REQUIRE(document.has_value());
  auto writer = nacar::json::Writer{};
  writer.value(document->root());
  const auto written = writer.finish();
  REQUIRE(written.has_value());
  CHECK(
      *written ==
      R"({"a":[1,2.5,"x ",null,true,{}],"n":-0,"big":9223372036854775808,"e":1E2})");
}

TEST_CASE("writer ignores every write after the first error")
{
  auto writer = nacar::json::Writer{};
  writer.key("a");
  writer.null();
  writer.boolean(true);
  writer.integer(1);
  writer.number(1.5);
  writer.string("text");
  writer.beginArray();
  writer.endArray();
  writer.beginObject();
  writer.key("b");
  writer.endObject();

  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}

TEST_CASE("writer ignores a parsed value written after the first error")
{
  const auto document = nacar::json::parse("[1]");
  REQUIRE(document.has_value());
  auto writer = nacar::json::Writer{};
  writer.key("a");
  writer.value(document->root());

  CHECK(failsWith(writer.finish(), errors::INVALID_STATE));
}
