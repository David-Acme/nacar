#pragma once

#include "textTestFonts.hxx"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>

namespace nacar::test
{
inline std::span<const std::byte> textTestFontBytes(std::string_view name)
{
  for (const auto& file : textTestFonts()) {
    if (file.name == name) {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

inline std::span<const std::byte> textTestFontBytes()
{
  return textTestFontBytes("nacar-test-sans.ttf");
}

inline std::span<const std::byte> textVariableTestFontBytes()
{
  return textTestFontBytes("nacar-test-variable.ttf");
}
}
