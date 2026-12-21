#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/id/id-errors.hxx>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/json/convert.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/json/writer.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/money/money-errors.hxx>
#include <nacar/base/money/money.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
namespace json = nacar::json;
namespace errors = nacar::json_errors;

struct Line
{
  std::string sku;
  nacar::Money unitPrice;
};

struct Order
{
  nacar::Uuid7 id;
  nacar::Instant createdAt;
  std::vector<Line> items;
};

const auto ORDER_ID = std::string_view{"0196f2c4-6f1a-7b2c-8d3e-4f5a6b7c8d9e"};
const auto ORDER_TEXT = std::string_view{
    R"({"id":"0196f2c4-6f1a-7b2c-8d3e-4f5a6b7c8d9e","createdAt":"2026-12-15T10:00:00.000Z","items":[{"sku":"A-1","unitPrice":{"minor":1050,"currency":"ARS"}},{"sku":"B-2","unitPrice":{"minor":99900,"currency":"ARS"}}]})"};

void writeMoney(const nacar::Money& value, json::Writer& writer)
{
  writer.beginObject();
  writer.key("minor");
  writer.integer(value.minor);
  writer.key("currency");
  writer.string(value.currency.code);
  writer.endObject();
}

nacar::Result<nacar::Money> readMoney(const json::Value& value)
{
  const auto minor = json::field<std::int64_t>(value, "minor");
  if (!minor) {
    return tl::unexpected<nacar::Error>{minor.error()};
  }
  const auto code = json::field<std::string>(value, "currency");
  if (!code) {
    return tl::unexpected<nacar::Error>{code.error()};
  }
  const auto currency = nacar::findCurrency(*code);
  if (!currency) {
    return tl::unexpected<nacar::Error>{currency.error()};
  }
  return nacar::Money{.minor = *minor, .currency = *currency};
}

void toJson(const Line& line, json::Writer& writer)
{
  writer.beginObject();
  writer.key("sku");
  writer.string(line.sku);
  writer.key("unitPrice");
  writeMoney(line.unitPrice, writer);
  writer.endObject();
}

nacar::Result<Line> fromJson(const json::Value& value, std::type_identity<Line>)
{
  auto sku = json::field<std::string>(value, "sku");
  if (!sku) {
    return tl::unexpected<nacar::Error>{sku.error()};
  }
  auto unitPrice =
      json::field<nacar::Money>(json::FieldRequest{.object = value,
                                                   .name = "unitPrice",
                                                   .reader = readMoney});
  if (!unitPrice) {
    return tl::unexpected<nacar::Error>{unitPrice.error()};
  }
  return Line{.sku = std::move(*sku), .unitPrice = *unitPrice};
}

void toJson(const Order& order, json::Writer& writer)
{
  writer.beginObject();
  writer.key("id");
  writer.string(order.id.toString());
  writer.key("createdAt");
  const auto createdAt = nacar::formatInstant(order.createdAt);
  if (!createdAt) {
    writer.reject(createdAt.error());
    return;
  }
  writer.string(*createdAt);
  writer.key("items");
  json::toJson(order.items, writer);
  writer.endObject();
}

nacar::Result<nacar::Uuid7> readUuid(const json::Value& value)
{
  const auto text = value.string();
  if (!text) {
    return tl::unexpected<nacar::Error>{text.error()};
  }
  return nacar::Uuid7::parse(*text);
}

nacar::Result<nacar::Instant> readInstant(const json::Value& value)
{
  const auto text = value.string();
  if (!text) {
    return tl::unexpected<nacar::Error>{text.error()};
  }
  return nacar::parseInstant(*text);
}

nacar::Result<Order> fromJson(const json::Value& value,
                              std::type_identity<Order>)
{
  auto id = json::field<nacar::Uuid7>(
      json::FieldRequest{.object = value, .name = "id", .reader = readUuid});
  if (!id) {
    return tl::unexpected<nacar::Error>{id.error()};
  }
  auto createdAt =
      json::field<nacar::Instant>(json::FieldRequest{.object = value,
                                                     .name = "createdAt",
                                                     .reader = readInstant});
  if (!createdAt) {
    return tl::unexpected<nacar::Error>{createdAt.error()};
  }
  auto items = json::field<std::vector<Line>>(value, "items");
  if (!items) {
    return tl::unexpected<nacar::Error>{items.error()};
  }
  return Order{.id = *id, .createdAt = *createdAt, .items = std::move(*items)};
}

json::Document documentOf(std::string_view text)
{
  auto result = json::parse(text);
  REQUIRE(result.has_value());
  return std::move(*result);
}

template <typename T>
nacar::Error errorOf(const nacar::Result<T>& result)
{
  if (result.has_value()) {
    return nacar::Error{};
  }
  return result.error();
}

const nacar::ErrorDefinition* fieldRule(const nacar::Error& error,
                                        std::size_t index)
{
  REQUIRE(error.fields.size() > index);
  return error.fields[index].rule;
}
}

TEST_CASE("a user type encodes to the expected JSON text")
{
  const auto order =
      Order{.id = nacar::Uuid7::parse(ORDER_ID).value(),
            .createdAt = nacar::parseInstant("2026-12-15T10:00:00Z").value(),
            .items =
                {Line{.sku = "A-1",
                      .unitPrice =
                          nacar::Money{.minor = 1050,
                                       .currency = nacar::currencies::ARS}},
                 Line{.sku = "B-2",
                      .unitPrice =
                          nacar::Money{.minor = 99900,
                                       .currency = nacar::currencies::ARS}}}};
  const auto text = json::encode(order);
  REQUIRE(text.has_value());
  CHECK(*text == ORDER_TEXT);
}

TEST_CASE("a user type decodes from the JSON text it encodes to")
{
  const auto document = documentOf(ORDER_TEXT);
  const auto order = json::decode<Order>(document.root());
  REQUIRE(order.has_value());
  CHECK(order->id.toString() == ORDER_ID);
  CHECK(order->createdAt ==
        nacar::parseInstant("2026-12-15T10:00:00Z").value());
  REQUIRE(order->items.size() == 2);
  CHECK(order->items[0].sku == "A-1");
  CHECK(order->items[1].unitPrice.minor == 99900);
  CHECK(order->items[1].unitPrice.currency == nacar::currencies::ARS);
}

TEST_CASE("decoding reports a missing member under its JSON path")
{
  const auto document = documentOf(
      R"({"id":"0196f2c4-6f1a-7b2c-8d3e-4f5a6b7c8d9e","createdAt":"2026-12-15T10:00:00Z","items":[{"sku":"A-1","unitPrice":{"minor":1,"currency":"ARS"}},{"sku":"B-2"}]})");
  const auto order = json::decode<Order>(document.root());
  const auto error = errorOf(order);
  CHECK(nacar::is(error, nacar::validate_errors::INVALID_FIELDS));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "items[1].unitPrice");
  CHECK(error.fields[0].rule == &errors::MISSING_FIELD);
}

TEST_CASE("decoding reports a nested wrong kind under the full JSON path")
{
  const auto document = documentOf(
      R"({"id":"0196f2c4-6f1a-7b2c-8d3e-4f5a6b7c8d9e","createdAt":"2026-12-15T10:00:00Z","items":[{"sku":"A-1","unitPrice":{"minor":1,"currency":"ARS"}},{"sku":"B-2","unitPrice":{"minor":1,"currency":"ARS"}},{"sku":"C-3","unitPrice":{"minor":"1","currency":"ARS"}}]})");
  const auto error = errorOf(json::decode<Order>(document.root()));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "items[2].unitPrice.minor");
  CHECK(error.fields[0].rule == &errors::WRONG_KIND);
}

TEST_CASE("decoding reports an unknown currency under its JSON path")
{
  const auto document = documentOf(
      R"({"id":"0196f2c4-6f1a-7b2c-8d3e-4f5a6b7c8d9e","createdAt":"2026-12-15T10:00:00Z","items":[{"sku":"A-1","unitPrice":{"minor":1,"currency":"ZZZ"}}]})");
  const auto error = errorOf(json::decode<Order>(document.root()));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "items[0].unitPrice");
  CHECK(error.fields[0].rule == &nacar::money_errors::UNKNOWN_CURRENCY);
}

TEST_CASE("decoding reports an invalid identifier under its field name")
{
  const auto document = documentOf(
      R"({"id":"not-a-uuid","createdAt":"2026-12-15T10:00:00Z","items":[]})");
  const auto error = errorOf(json::decode<Order>(document.root()));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "id");
  CHECK(error.fields[0].rule == &nacar::id_errors::INVALID_UUID);
}

TEST_CASE("decoding reports an invalid instant under its field name")
{
  const auto document = documentOf(
      R"({"id":"0196f2c4-6f1a-7b2c-8d3e-4f5a6b7c8d9e","createdAt":"yesterday","items":[]})");
  const auto error = errorOf(json::decode<Order>(document.root()));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "createdAt");
  CHECK(error.fields[0].rule == &nacar::time_errors::INVALID_INSTANT);
}

TEST_CASE("decoding a non-object for a user type reports a wrong kind")
{
  const auto document = documentOf("[1]");
  const auto error = errorOf(json::decode<Order>(document.root()));
  CHECK(nacar::is(error, errors::WRONG_KIND));
  CHECK(error.fields.empty());
}

TEST_CASE("decoding reports an element of the wrong kind under its index")
{
  const auto document = documentOf(R"(["1",2])");
  const auto error =
      errorOf(json::decode<std::vector<std::int64_t>>(document.root()));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "[0]");
  CHECK(error.fields[0].rule == &errors::WRONG_KIND);
}

TEST_CASE("decoding reports a missing primitive member under its name")
{
  const auto document = documentOf(R"({"other":1})");
  const auto error =
      errorOf(json::field<std::int64_t>(document.root(), "count"));
  REQUIRE(error.fields.size() == 1);
  CHECK(error.fields[0].field == "count");
  CHECK(fieldRule(error, 0) == &errors::MISSING_FIELD);
}

TEST_CASE("field reports a non-object parent as a wrong kind without a path")
{
  const auto document = documentOf("[1]");
  const auto error = errorOf(json::field<std::int64_t>(document.root(), "x"));
  CHECK(nacar::is(error, errors::WRONG_KIND));
  CHECK(error.fields.empty());
}

TEST_CASE("decoding reports an integer outside int64 as the top-level error")
{
  const auto document = documentOf("9223372036854775808");
  const auto error = errorOf(json::decode<std::int64_t>(document.root()));
  CHECK(nacar::is(error, errors::INTEGER_OUT_OF_RANGE));
}

TEST_CASE("decode reads each primitive type from its JSON kind")
{
  const auto flag = documentOf("true");
  const auto count = documentOf("-42");
  const auto ratio = documentOf("10");
  const auto name = documentOf("\"nacar\"");
  CHECK(json::decode<bool>(flag.root()).value());
  CHECK(json::decode<std::int64_t>(count.root()).value() == -42);
  CHECK(json::decode<double>(ratio.root()).value() == 10.0);
  CHECK(json::decode<std::string>(name.root()).value() == "nacar");
}

TEST_CASE("encode writes primitives, strings and vectors")
{
  CHECK(json::encode(true).value() == "true");
  CHECK(json::encode(std::int64_t{-5}).value() == "-5");
  CHECK(json::encode(2.5).value() == "2.5");
  CHECK(json::encode(std::string{"x"}).value() == "\"x\"");
  CHECK(json::encode(std::string_view{"literal"}).value() == "\"literal\"");
  CHECK(json::encode(std::vector<std::int64_t>{1, 2}).value() == "[1,2]");
  CHECK(json::encode(std::vector<std::string>{}).value() == "[]");
}

TEST_CASE("encode rejects a value that is not finite")
{
  const auto error =
      errorOf(json::encode(std::numeric_limits<double>::infinity()));
  CHECK(nacar::is(error, errors::NON_FINITE));
}

TEST_CASE("encode copies a parsed document back to the same text")
{
  const auto text = std::string{R"({"a":[1,2.50,"\u2028",null]})"};
  const auto document = documentOf(text);
  const auto written = json::encode(document.root());
  REQUIRE(written.has_value());
  CHECK(*written == text);
}
