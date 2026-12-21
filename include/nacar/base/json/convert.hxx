#pragma once

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/json/writer.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace nacar::json_detail
{
inline std::string joinPath(std::string_view prefix, std::string_view path)
{
  if (!path.empty() && path.front() == '[') {
    return std::string{prefix} + std::string{path};
  }
  return std::string{prefix} + "." + std::string{path};
}

inline Error atPath(std::string prefix, const Error& error)
{
  if (error.fields.empty()) {
    return Error{.definition = &validate_errors::INVALID_FIELDS,
                 .detail = {},
                 .fields = {FieldError{.field = std::move(prefix),
                                       .rule = error.definition}}};
  }
  auto fields = std::vector<FieldError>{};
  fields.reserve(error.fields.size());
  for (const auto& field : error.fields) {
    fields.push_back(
        FieldError{.field = joinPath(prefix, field.field), .rule = field.rule});
  }
  return Error{.definition = &validate_errors::INVALID_FIELDS,
               .detail = {},
               .fields = std::move(fields)};
}
}

namespace nacar::json
{
inline void toJson(const Value& value, Writer& writer)
{
  writer.value(value);
}

inline void toJson(bool value, Writer& writer)
{
  writer.boolean(value);
}

inline void toJson(std::int64_t value, Writer& writer)
{
  writer.integer(value);
}

inline void toJson(double value, Writer& writer)
{
  writer.number(value);
}

inline void toJson(std::string_view value, Writer& writer)
{
  writer.string(value);
}

void toJson(const char* value, Writer& writer) = delete;

template <typename T>
void toJson(const std::vector<T>& values, Writer& writer)
{
  writer.beginArray();
  for (const auto& value : values) {
    toJson(value, writer);
  }
  writer.endArray();
}

template <typename T>
Result<std::string> encode(const T& value)
{
  auto writer = Writer{};
  toJson(value, writer);
  return writer.finish();
}

inline Result<bool> fromJson(const Value& json, std::type_identity<bool>)
{
  return json.boolean();
}

inline Result<std::int64_t> fromJson(const Value& json,
                                     std::type_identity<std::int64_t>)
{
  return json.integer();
}

inline Result<double> fromJson(const Value& json, std::type_identity<double>)
{
  return json.number();
}

inline Result<std::string> fromJson(const Value& json,
                                    std::type_identity<std::string>)
{
  return json.string().map(
      [](std::string_view text) { return std::string{text}; });
}

template <typename T>
Result<T> decode(const Value& json)
{
  return fromJson(json, std::type_identity<T>{});
}

template <typename T>
Result<std::vector<T>> fromJson(const Value& json,
                                std::type_identity<std::vector<T>>)
{
  const auto items = json.elements();
  if (!items) {
    return tl::unexpected<Error>{items.error()};
  }
  auto values = std::vector<T>{};
  values.reserve(items->size());
  for (std::size_t index = 0; index < items->size(); ++index) {
    auto value = decode<T>((*items)[index]);
    if (!value) {
      return tl::unexpected<Error>{
          json_detail::atPath("[" + std::to_string(index) + "]",
                              value.error())};
    }
    values.push_back(std::move(*value));
  }
  return values;
}

template <typename Reader>
struct FieldRequest
{
  const Value& object;
  std::string_view name;
  Reader reader;
};

template <typename T, typename Reader>
Result<T> field(FieldRequest<Reader> request)
{
  if (request.object.kind() != Kind::object) {
    return fail(json_errors::WRONG_KIND, "expected an object");
  }
  const auto member = request.object.member(request.name);
  if (!member) {
    return tl::unexpected<Error>{
        json_detail::atPath(std::string{request.name}, member.error())};
  }
  auto value = request.reader(*member);
  if (!value) {
    return tl::unexpected<Error>{
        json_detail::atPath(std::string{request.name}, value.error())};
  }
  return std::move(*value);
}

template <typename T>
Result<T> field(const Value& object, std::string_view name)
{
  return field<T>(FieldRequest{.object = object,
                               .name = name,
                               .reader = [](const Value& json) {
                                 return decode<T>(json);
                               }});
}
}
