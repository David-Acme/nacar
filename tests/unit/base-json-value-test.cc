#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
namespace errors = nacar::json_errors;
using nacar::json::Kind;

nacar::json::Document documentOf(std::string_view text)
{
  auto result = nacar::json::parse(text);
  REQUIRE(result.has_value());
  return std::move(*result);
}

template <typename T>
bool failsWith(const nacar::Result<T>& result,
               const nacar::ErrorDefinition& code)
{
  return !result && nacar::is(result.error(), code);
}
}

TEST_CASE("value reports the kind of every JSON type")
{
  CHECK(documentOf("null").root().kind() == Kind::null);
  CHECK(documentOf("false").root().kind() == Kind::boolean);
  CHECK(documentOf("7").root().kind() == Kind::integer);
  CHECK(documentOf("-7").root().kind() == Kind::integer);
  CHECK(documentOf("7.0").root().kind() == Kind::number);
  CHECK(documentOf("7e0").root().kind() == Kind::number);
  CHECK(documentOf("\"x\"").root().kind() == Kind::string);
  CHECK(documentOf("[]").root().kind() == Kind::array);
  CHECK(documentOf("{}").root().kind() == Kind::object);
}

TEST_CASE("boolean returns the value of a boolean")
{
  const auto document = documentOf("[true,false]");
  const auto items = document.root().elements();
  REQUIRE(items.has_value());
  CHECK((*items)[0].boolean().value() == true);
  CHECK((*items)[1].boolean().value() == false);
}

TEST_CASE("boolean rejects every other kind with a wrong kind error")
{
  const auto document = documentOf("[null,1,\"true\",[],{}]");
  const auto items = document.root().elements();
  REQUIRE(items.has_value());
  for (const auto& item : *items) {
    CHECK(failsWith(item.boolean(), errors::WRONG_KIND));
  }
}

TEST_CASE("integer returns the int64 minimum and maximum exactly")
{
  const auto low = documentOf("-9223372036854775808").root().integer();
  const auto high = documentOf("9223372036854775807").root().integer();
  REQUIRE(low.has_value());
  REQUIRE(high.has_value());
  CHECK(*low == std::numeric_limits<std::int64_t>::min());
  CHECK(*high == std::numeric_limits<std::int64_t>::max());
}

TEST_CASE("integer reports one past the int64 maximum as an overflow")
{
  CHECK(failsWith(documentOf("9223372036854775808").root().integer(),
                  errors::INTEGER_OUT_OF_RANGE));
}

TEST_CASE("integer reports one past the int64 minimum as an overflow")
{
  CHECK(failsWith(documentOf("-9223372036854775809").root().integer(),
                  errors::INTEGER_OUT_OF_RANGE));
}

TEST_CASE("integer reports a huge integer literal as an overflow")
{
  const auto huge = std::string(400, '9');
  CHECK(failsWith(documentOf(huge).root().integer(),
                  errors::INTEGER_OUT_OF_RANGE));
}

TEST_CASE("integer treats negative zero as zero")
{
  const auto value = documentOf("-0").root().integer();
  REQUIRE(value.has_value());
  CHECK(*value == 0);
}

TEST_CASE("integer rejects fractions and exponents as a wrong kind")
{
  CHECK(failsWith(documentOf("1.0").root().integer(), errors::WRONG_KIND));
  CHECK(failsWith(documentOf("1e2").root().integer(), errors::WRONG_KIND));
}

TEST_CASE("value reports a capital E exponent as a number, not an integer")
{
  CHECK(documentOf("1E2").root().kind() == Kind::number);
  CHECK(documentOf("-2E-3").root().kind() == Kind::number);
  CHECK(failsWith(documentOf("1E2").root().integer(), errors::WRONG_KIND));
  const auto value = documentOf("1E2").root().number();
  REQUIRE(value.has_value());
  CHECK(*value == 100.0);
}

TEST_CASE("number reads integer and fraction literals as doubles")
{
  const auto whole = documentOf("10").root().number();
  const auto fraction = documentOf("1.5").root().number();
  const auto exponent = documentOf("-2.5e3").root().number();
  REQUIRE(whole.has_value());
  REQUIRE(fraction.has_value());
  REQUIRE(exponent.has_value());
  CHECK(*whole == 10.0);
  CHECK(*fraction == 1.5);
  CHECK(*exponent == -2500.0);
}

TEST_CASE("number returns the nearest double for seventeen digits")
{
  const auto value = documentOf("0.30000000000000004").root().number();
  REQUIRE(value.has_value());
  CHECK(*value == 0.1 + 0.2);
}

TEST_CASE("number reports a value above the double range as an error")
{
  CHECK(failsWith(documentOf("1e400").root().number(),
                  errors::NUMBER_OUT_OF_RANGE));
  CHECK(failsWith(documentOf("-1e400").root().number(),
                  errors::NUMBER_OUT_OF_RANGE));
}

TEST_CASE("number rejects non-number kinds with a wrong kind error")
{
  CHECK(failsWith(documentOf("\"1\"").root().number(), errors::WRONG_KIND));
  CHECK(failsWith(documentOf("null").root().number(), errors::WRONG_KIND));
}

TEST_CASE("string returns the decoded text of every escape")
{
  const auto document =
      documentOf("\"\\\" \\\\ \\/ \\b \\f \\n \\r \\t \\u0041 \\u00e9 "
                 "\\uD834\\uDD1E\"");
  const auto text = document.root().string();
  REQUIRE(text.has_value());
  CHECK(*text == "\" \\ / \b \f \n \r \t A \xC3\xA9 \xF0\x9D\x84\x9E");
}

TEST_CASE("string rejects non-string kinds with a wrong kind error")
{
  CHECK(failsWith(documentOf("1").root().string(), errors::WRONG_KIND));
  CHECK(failsWith(documentOf("[\"a\"]").root().string(), errors::WRONG_KIND));
}

TEST_CASE("elements returns the items of an array in document order")
{
  const auto document = documentOf("[1,\"a\",true,null]");
  const auto items = document.root().elements();
  REQUIRE(items.has_value());
  REQUIRE(items->size() == 4);
  CHECK((*items)[0].kind() == Kind::integer);
  CHECK((*items)[1].kind() == Kind::string);
  CHECK((*items)[2].kind() == Kind::boolean);
  CHECK((*items)[3].kind() == Kind::null);
}

TEST_CASE("elements returns an empty list for an empty array")
{
  const auto document = documentOf("[]");
  const auto items = document.root().elements();
  REQUIRE(items.has_value());
  CHECK(items->empty());
}

TEST_CASE("elements rejects non-array kinds with a wrong kind error")
{
  CHECK(failsWith(documentOf("{}").root().elements(), errors::WRONG_KIND));
  CHECK(failsWith(documentOf("\"[]\"").root().elements(), errors::WRONG_KIND));
}

TEST_CASE("member returns the value of a named member")
{
  const auto document = documentOf(R"({"a":1,"b":"x"})");
  const auto member = document.root().member("b");
  REQUIRE(member.has_value());
  CHECK(member->string().value() == "x");
}

TEST_CASE("member reports a missing member as a missing field")
{
  const auto document = documentOf("{\"a\":1}");
  CHECK(failsWith(document.root().member("c"), errors::MISSING_FIELD));
}

TEST_CASE("member rejects non-object kinds with a wrong kind error")
{
  CHECK(failsWith(documentOf("[1]").root().member("a"), errors::WRONG_KIND));
}

TEST_CASE("member returns the first of several members with the same name")
{
  const auto document = documentOf(R"({"a":1,"a":2})");
  const auto member = document.root().member("a");
  REQUIRE(member.has_value());
  CHECK(member->integer().value() == 1);
}

TEST_CASE("member compares names by their full length including NUL bytes")
{
  const auto document = documentOf(R"({"a\u0000b":1})");
  const auto name = std::string_view{"a\0b", 3};
  CHECK(document.root().contains(name));
  CHECK(document.root().member(name).has_value());
  CHECK(!(document.root().contains("a")));
}

TEST_CASE("contains reports whether an object has a member")
{
  const auto document = documentOf("{\"a\":null}");
  CHECK(document.root().contains("a"));
  CHECK(!(document.root().contains("b")));
  CHECK(!(documentOf("[\"a\"]").root().contains("a")));
}
