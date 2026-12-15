#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/json/writer.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>
#include <yyjson.h>

namespace nacar::json
{
namespace
{
constexpr auto HEX_DIGITS = std::string_view{"0123456789abcdef"};
constexpr auto LINE_SEPARATOR = std::string_view{"\xE2\x80\xA8"};
constexpr auto PARAGRAPH_SEPARATOR = std::string_view{"\xE2\x80\xA9"};
constexpr auto SEPARATOR_BYTES = std::size_t{3};

struct CopyStep
{
  yyjson_val* node = nullptr;
  yyjson_val* key = nullptr;
  bool close = false;
};

Error makeError(const ErrorDefinition& definition, std::string detail)
{
  return Error{.definition = &definition,
               .detail = std::move(detail),
               .fields = {}};
}

void appendString(std::string& out, std::string_view text)
{
  out.push_back('"');
  for (auto index = std::size_t{0}; index < text.size(); ++index) {
    if (text.substr(index, SEPARATOR_BYTES) == LINE_SEPARATOR) {
      out += "\\u2028";
      index += SEPARATOR_BYTES - 1;
      continue;
    }
    if (text.substr(index, SEPARATOR_BYTES) == PARAGRAPH_SEPARATOR) {
      out += "\\u2029";
      index += SEPARATOR_BYTES - 1;
      continue;
    }
    const auto value = static_cast<unsigned char>(text[index]);
    switch (value) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (value < 0x20) {
          out += "\\u00";
          out.push_back(HEX_DIGITS[value >> 4U]);
          out.push_back(HEX_DIGITS[value & 0xFU]);
        }
        else {
          out.push_back(static_cast<char>(value));
        }
        break;
    }
  }
  out.push_back('"');
}
}

void Writer::null()
{
  if (!beginValue()) {
    return;
  }
  out_ += "null";
  endValue();
}

void Writer::boolean(bool value)
{
  if (!beginValue()) {
    return;
  }
  out_ += value ? "true" : "false";
  endValue();
}

void Writer::integer(std::int64_t value)
{
  if (!beginValue()) {
    return;
  }
  auto buffer = std::array<char, 24>{};
  const auto result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  out_.append(buffer.data(), result.ptr);
  endValue();
}

void Writer::number(double value)
{
  if (!beginValue()) {
    return;
  }
  if (!std::isfinite(value)) {
    reject(makeError(json_errors::NON_FINITE,
                     "NaN and infinity are not written as JSON numbers"));
    return;
  }
  auto buffer = std::array<char, 32>{};
  const auto result =
      std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
  const auto text =
      std::string_view{buffer.data(),
                       static_cast<std::size_t>(result.ptr - buffer.data())};
  out_ += text;
  if (text.find_first_of(".eE") == std::string_view::npos) {
    out_ += ".0";
  }
  endValue();
}

void Writer::string(std::string_view text)
{
  if (!beginValue()) {
    return;
  }
  if (!isValidUtf8(text)) {
    reject(makeError(json_errors::INVALID_UTF8,
                     "a string value is not well-formed UTF-8"));
    return;
  }
  appendString(out_, text);
  endValue();
}

void Writer::beginArray()
{
  if (!beginValue()) {
    return;
  }
  out_.push_back('[');
  frames_.push_back(Frame{.object = false});
}

void Writer::endArray()
{
  if (error_) {
    return;
  }
  if (frames_.empty() || frames_.back().object) {
    reject(makeError(json_errors::INVALID_STATE,
                     "endArray without an open array"));
    return;
  }
  out_.push_back(']');
  frames_.pop_back();
  endValue();
}

void Writer::beginObject()
{
  if (!beginValue()) {
    return;
  }
  out_.push_back('{');
  frames_.push_back(Frame{.object = true});
}

void Writer::key(std::string_view name)
{
  if (error_) {
    return;
  }
  if (frames_.empty() || !frames_.back().object || frames_.back().keyWritten) {
    reject(makeError(json_errors::INVALID_STATE,
                     "a key needs an open object and no pending key"));
    return;
  }
  if (!isValidUtf8(name)) {
    reject(makeError(json_errors::INVALID_UTF8,
                     "a member name is not well-formed UTF-8"));
    return;
  }
  auto& frame = frames_.back();
  if (!frame.empty) {
    out_.push_back(',');
  }
  frame.empty = false;
  appendString(out_, name);
  out_.push_back(':');
  frame.keyWritten = true;
}

void Writer::endObject()
{
  if (error_) {
    return;
  }
  if (frames_.empty() || !frames_.back().object || frames_.back().keyWritten) {
    reject(makeError(json_errors::INVALID_STATE,
                     "endObject without an open object or with a pending key"));
    return;
  }
  out_.push_back('}');
  frames_.pop_back();
  endValue();
}

void Writer::value(const Value& item)
{
  if (error_) {
    return;
  }
  copy(item.node_);
}

void Writer::reject(Error error)
{
  if (!error_) {
    error_ = std::move(error);
  }
}

Result<std::string> Writer::finish()
{
  if (error_) {
    return tl::unexpected<Error>{*error_};
  }
  if (!complete_ || !frames_.empty()) {
    return fail(json_errors::INVALID_STATE,
                "no complete JSON value was written");
  }
  return std::move(out_);
}

bool Writer::beginValue()
{
  if (error_) {
    return false;
  }
  if (frames_.empty()) {
    if (complete_) {
      reject(makeError(json_errors::INVALID_STATE,
                       "a second top-level value was written"));
      return false;
    }
    return true;
  }
  auto& frame = frames_.back();
  if (frame.object) {
    if (!frame.keyWritten) {
      reject(makeError(json_errors::INVALID_STATE,
                       "a value inside an object needs a key first"));
      return false;
    }
    frame.keyWritten = false;
    return true;
  }
  if (!frame.empty) {
    out_.push_back(',');
  }
  frame.empty = false;
  return true;
}

void Writer::endValue()
{
  if (frames_.empty()) {
    complete_ = true;
  }
}

void Writer::copy(void* root)
{
  auto steps =
      std::vector<CopyStep>{CopyStep{.node = static_cast<yyjson_val*>(root)}};
  while (!steps.empty()) {
    const auto step = steps.back();
    steps.pop_back();
    if (step.close) {
      if (yyjson_is_arr(step.node)) {
        endArray();
      }
      else {
        endObject();
      }
      continue;
    }
    if (step.key != nullptr) {
      key(std::string_view{yyjson_get_str(step.key), yyjson_get_len(step.key)});
    }
    auto* node = step.node;
    auto children = std::vector<CopyStep>{};
    if (yyjson_is_arr(node)) {
      beginArray();
      auto iter = yyjson_arr_iter{};
      yyjson_arr_iter_init(node, &iter);
      while (auto* item = yyjson_arr_iter_next(&iter)) {
        children.push_back(CopyStep{.node = item});
      }
    }
    else if (yyjson_is_obj(node)) {
      beginObject();
      auto iter = yyjson_obj_iter{};
      yyjson_obj_iter_init(node, &iter);
      while (auto* name = yyjson_obj_iter_next(&iter)) {
        children.push_back(
            CopyStep{.node = yyjson_obj_iter_get_val(name), .key = name});
      }
    }
    else if (yyjson_is_raw(node)) {
      if (beginValue()) {
        out_.append(yyjson_get_raw(node), yyjson_get_len(node));
        endValue();
      }
      continue;
    }
    else if (yyjson_is_null(node)) {
      null();
      continue;
    }
    else if (yyjson_is_bool(node)) {
      boolean(yyjson_get_bool(node));
      continue;
    }
    else {
      string(std::string_view{yyjson_get_str(node), yyjson_get_len(node)});
      continue;
    }
    steps.push_back(CopyStep{.node = node, .close = true});
    steps.insert(steps.end(), children.rbegin(), children.rend());
  }
}
}
