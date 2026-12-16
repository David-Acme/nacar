#pragma once

#include "textTestFonts.hxx"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>

namespace nacar::test
{
inline std::span<const std::byte> textTestFontBytes()
{
  for (const auto& file : textTestFonts()) {
    if (file.name == "nacar-test-sans.ttf") {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}
}
