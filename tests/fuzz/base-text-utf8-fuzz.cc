#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/text/normalize.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>

namespace
{
void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

bool decodesWhole(std::string_view text)
{
  while (!text.empty()) {
    const auto decoded = nacar::decodeUtf8(text);
    if (!decoded) {
      return false;
    }
    text.remove_prefix(decoded->size);
  }
  return true;
}

void checkRoundTrip(std::string_view text)
{
  while (!text.empty()) {
    const auto decoded = nacar::decodeUtf8(text);
    if (!decoded) {
      std::abort();
    }
    auto encoded = std::string{};
    require(nacar::appendUtf8(encoded, decoded->value).has_value());
    require(encoded == text.substr(0, decoded->size));
    text.remove_prefix(decoded->size);
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto text = std::string_view{bytes};
  const auto valid = nacar::isValidUtf8(text);
  require(valid == decodesWhole(text));
  require(nacar::countCodePoints(text) <= text.size());

  const auto normalized = nacar::normalizeNfc(text);
  const auto folded = nacar::foldCase(text);
  if (valid) {
    checkRoundTrip(text);
    require(nacar::countCodePoints(text) > 0 || text.empty());
    require(normalized.has_value());
    require(nacar::isValidUtf8(*normalized));
    const auto again = nacar::normalizeNfc(*normalized);
    require(again.has_value() && *again == *normalized);
    require(folded.has_value());
    require(nacar::isValidUtf8(*folded));
    const auto foldedAgain = nacar::foldCase(*folded);
    require(foldedAgain.has_value() && *foldedAgain == *folded);
  }
  else {
    require(!normalized.has_value() &&
            nacar::is(normalized.error(), nacar::text_errors::INVALID_UTF8));
    require(!folded.has_value() &&
            nacar::is(folded.error(), nacar::text_errors::INVALID_UTF8));
  }
  return 0;
}
