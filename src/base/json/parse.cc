#include <cstddef>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/json/json-errors.hxx>
#include <nacar/base/json/json.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <yyjson.h>

namespace nacar::json
{
namespace detail
{
struct Tree
{
  std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> doc;
};
}

namespace
{
constexpr auto READ_FLAGS = YYJSON_READ_NUMBER_AS_RAW;

struct Pending
{
  yyjson_val* node = nullptr;
  std::size_t level = 0;
};

bool withinDepth(yyjson_val* root)
{
  auto pending = std::vector<Pending>{Pending{.node = root, .level = 1}};
  while (!pending.empty()) {
    const auto current = pending.back();
    pending.pop_back();
    const auto isArray = yyjson_is_arr(current.node);
    if (!isArray && !yyjson_is_obj(current.node)) {
      continue;
    }
    if (current.level > MAX_DEPTH) {
      return false;
    }
    if (isArray) {
      auto iter = yyjson_arr_iter{};
      yyjson_arr_iter_init(current.node, &iter);
      while (auto* item = yyjson_arr_iter_next(&iter)) {
        pending.push_back(Pending{.node = item, .level = current.level + 1});
      }
    }
    else {
      auto iter = yyjson_obj_iter{};
      yyjson_obj_iter_init(current.node, &iter);
      while (auto* key = yyjson_obj_iter_next(&iter)) {
        pending.push_back(Pending{.node = yyjson_obj_iter_get_val(key),
                                  .level = current.level + 1});
      }
    }
  }
  return true;
}
}

Document::Document(std::unique_ptr<detail::Tree> tree) : tree_{std::move(tree)}
{
}

Document::Document(Document&& other) noexcept = default;

Document& Document::operator=(Document&& other) noexcept = default;

Document::~Document() = default;

Value Document::root() const
{
  return Value{yyjson_doc_get_root(tree_->doc.get())};
}

Result<Document> parse(std::string_view text)
{
  if (text.size() > MAX_INPUT_BYTES) {
    return fail(json_errors::TOO_LARGE,
                "the input is larger than MAX_INPUT_BYTES");
  }
  if (!isValidUtf8(text)) {
    return fail(json_errors::INVALID_UTF8,
                "the input is not well-formed UTF-8");
  }
  auto buffer = std::string{text};
  auto error = yyjson_read_err{};
  auto doc = std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)>{
      yyjson_read_opts(buffer.data(), buffer.size(), READ_FLAGS, nullptr,
                       &error),
      &yyjson_doc_free};
  if (!doc) {
    return fail(json_errors::INVALID_JSON,
                std::string{error.msg == nullptr ? "" : error.msg} +
                    " at byte " + std::to_string(error.pos));
  }
  if (!withinDepth(yyjson_doc_get_root(doc.get()))) {
    return fail(json_errors::TOO_DEEP, "the nesting is deeper than MAX_DEPTH");
  }
  return Document{
      std::make_unique<detail::Tree>(detail::Tree{.doc = std::move(doc)})};
}
}
