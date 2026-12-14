#pragma once

#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace nacar
{
struct DecodedCodePoint
{
  char32_t value;
  std::size_t size;
};

bool isValidUtf8(std::string_view text);
std::optional<DecodedCodePoint> decodeUtf8(std::string_view text);
std::size_t countCodePoints(std::string_view text);
Result<void> appendUtf8(std::string& out, char32_t value);
}
