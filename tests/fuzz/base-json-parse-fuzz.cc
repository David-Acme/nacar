#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/json/convert.hxx>
#include <nacar/base/json/json.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

void checkAccessors(const nacar::json::Value& root)
{
  auto pending = std::vector<nacar::json::Value>{root};
  while (!pending.empty()) {
    const auto value = pending.back();
    pending.pop_back();
    const auto kind = value.kind();
    require(value.boolean().has_value() ==
            (kind == nacar::json::Kind::boolean));
    require(value.string().has_value() == (kind == nacar::json::Kind::string));
    if (kind != nacar::json::Kind::integer) {
      require(!value.integer().has_value());
    }
    if (kind != nacar::json::Kind::integer &&
        kind != nacar::json::Kind::number) {
      require(!value.number().has_value());
    }
    require(value.elements().has_value() == (kind == nacar::json::Kind::array));
    require(value.member("a").has_value() == value.contains("a"));
    if (const auto items = value.elements(); items.has_value()) {
      pending.insert(pending.end(), items->begin(), items->end());
    }
  }
}

void checkRoundTrip(const nacar::json::Document& document)
{
  const auto first = nacar::json::encode(document.root());
  require(first.has_value());
  const auto again = nacar::json::parse(*first);
  require(again.has_value());
  const auto second = nacar::json::encode(again->root());
  require(second.has_value() && *second == *first);
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto document = nacar::json::parse(bytes);
  if (!document) {
    require(document.error().definition != nullptr);
    return 0;
  }
  checkAccessors(document->root());
  checkRoundTrip(*document);
  return 0;
}
