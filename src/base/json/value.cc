#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/text/number.hxx>
#include <string>
#include <string_view>
#include <vector>
#include <yyjson.h>

namespace nacar::json
{
namespace
{
std::string_view rawText(yyjson_val* node)
{
  return std::string_view{yyjson_get_raw(node), yyjson_get_len(node)};
}

bool isIntegerText(std::string_view text)
{
  return text.find_first_of(".eE") == std::string_view::npos;
}
}

Kind Value::kind() const
{
  auto* node = static_cast<yyjson_val*>(node_);
  if (yyjson_is_raw(node)) {
    return isIntegerText(rawText(node)) ? Kind::integer : Kind::number;
  }
  if (yyjson_is_null(node)) {
    return Kind::null;
  }
  if (yyjson_is_bool(node)) {
    return Kind::boolean;
  }
  if (yyjson_is_str(node)) {
    return Kind::string;
  }
  if (yyjson_is_arr(node)) {
    return Kind::array;
  }
  return Kind::object;
}

Result<bool> Value::boolean() const
{
  if (kind() != Kind::boolean) {
    return fail(json_errors::WRONG_KIND, "expected a boolean");
  }
  return yyjson_get_bool(static_cast<yyjson_val*>(node_));
}

Result<std::int64_t> Value::integer() const
{
  if (kind() != Kind::integer) {
    return fail(json_errors::WRONG_KIND, "expected an integer");
  }
  const auto text = rawText(static_cast<yyjson_val*>(node_));
  const auto value = toNumber<std::int64_t>(text);
  if (!value) {
    return fail(json_errors::INTEGER_OUT_OF_RANGE, std::string{text});
  }
  return *value;
}

Result<double> Value::number() const
{
  if (kind() != Kind::integer && kind() != Kind::number) {
    return fail(json_errors::WRONG_KIND, "expected a number");
  }
  const auto text = rawText(static_cast<yyjson_val*>(node_));
  const auto value = toNumber<double>(text);
  if (!value) {
    return fail(json_errors::NUMBER_OUT_OF_RANGE, std::string{text});
  }
  return *value;
}

Result<std::string_view> Value::string() const
{
  auto* node = static_cast<yyjson_val*>(node_);
  if (kind() != Kind::string) {
    return fail(json_errors::WRONG_KIND, "expected a string");
  }
  return std::string_view{yyjson_get_str(node), yyjson_get_len(node)};
}

Result<std::vector<Value>> Value::elements() const
{
  auto* node = static_cast<yyjson_val*>(node_);
  if (kind() != Kind::array) {
    return fail(json_errors::WRONG_KIND, "expected an array");
  }
  auto iter = yyjson_arr_iter{};
  yyjson_arr_iter_init(node, &iter);
  auto items = std::vector<Value>{};
  items.reserve(yyjson_arr_size(node));
  while (auto* item = yyjson_arr_iter_next(&iter)) {
    items.push_back(Value{item});
  }
  return items;
}

bool Value::contains(std::string_view name) const
{
  auto* node = static_cast<yyjson_val*>(node_);
  return kind() == Kind::object &&
         yyjson_obj_getn(node, name.data(), name.size()) != nullptr;
}

Result<Value> Value::member(std::string_view name) const
{
  auto* node = static_cast<yyjson_val*>(node_);
  if (kind() != Kind::object) {
    return fail(json_errors::WRONG_KIND, "expected an object");
  }
  auto* child = yyjson_obj_getn(node, name.data(), name.size());
  if (child == nullptr) {
    return fail(json_errors::MISSING_FIELD, std::string{name});
  }
  return Value{child};
}
}
